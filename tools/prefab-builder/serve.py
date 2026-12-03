"""Serve the editor and store its private F1 queue on the local machine."""
import argparse
import base64
import binascii
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import mimetypes
from pathlib import Path
import re
import shutil
import subprocess
from urllib.parse import unquote, urlsplit
from uuid import uuid4
import webbrowser

ROOT = Path(__file__).resolve().parent
CATALOG = ROOT.parents[1] / "assets" / "catalog"
QUEUE = ROOT / "dev" / "bugs"
MAX_REPORT = 24 * 1024 * 1024
EDITOR_FILES = {"index.html", "style.css", "app.mjs", "model.mjs", "mesh.mjs",
                "view.mjs", "geometry.json"}


def build_revision():
    try:
        return subprocess.check_output(
            ["git", "-C", str(ROOT), "rev-parse", "--short", "HEAD"],
            stderr=subprocess.DEVNULL, text=True, timeout=3).strip()
    except (OSError, subprocess.SubprocessError):
        return "local"


def png_data(value):
    prefix = "data:image/png;base64,"
    if not isinstance(value, str) or not value.startswith(prefix):
        raise ValueError("Expected a PNG screenshot.")
    try:
        data = base64.b64decode(value[len(prefix):], validate=True)
    except binascii.Error as error:
        raise ValueError("Invalid screenshot encoding.") from error
    if not data.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError("Invalid PNG signature.")
    return data


def publish_report(payload, build):
    if not isinstance(payload, dict):
        raise ValueError("Expected a report object.")
    screenshot = png_data(payload.get("screenshot"))
    annotated = png_data(payload["annotated"]) if payload.get("annotated") else None
    description = payload.get("description", "")
    context = payload.get("context", {})
    if not isinstance(description, str) or len(description) > 8000 or not isinstance(context, dict):
        raise ValueError("Invalid report description or context.")
    now = datetime.now(timezone.utc)
    report_id = now.strftime("%Y%m%dT%H%M%S") + "-" + uuid4().hex[:12]
    QUEUE.mkdir(parents=True, exist_ok=True)
    staging = QUEUE / (".pending-" + report_id)
    staging.mkdir()
    try:
        (staging / "screenshot.png").write_bytes(screenshot)
        if annotated:
            (staging / "annotated.png").write_bytes(annotated)
        report = dict(id=report_id, status="new", severity=None, app="DarkCraft Prefab Builder",
                      created_utc=now.isoformat(), build=build, context=context,
                      screenshot="screenshot.png", annotated="annotated.png" if annotated else None,
                      description=description, reproduction=[], investigation=None,
                      fix_revision=None, verification=None)
        write_json(staging / "report.json", report)
        staging.rename(QUEUE / report_id)
    finally:
        if staging.exists():
            shutil.rmtree(staging)
    return report_id


def write_json(path, value):
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps(value, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    temporary.replace(path)


def update_report(report_id, payload):
    if not re.fullmatch(r"\d{8}T\d{6}-[a-f0-9]{12}", report_id):
        raise ValueError("Invalid report ID.")
    directory = QUEUE / report_id
    path = directory / "report.json"
    if not path.is_file():
        raise ValueError("Unknown report.")
    description = payload.get("description", "")
    if not isinstance(description, str) or len(description) > 8000:
        raise ValueError("Invalid report description.")
    report = json.loads(path.read_text(encoding="utf-8"))
    if payload.get("annotated"):
        (directory / "annotated.png").write_bytes(png_data(payload["annotated"]))
        report["annotated"] = "annotated.png"
    report["description"] = description
    write_json(path, report)


class EditorHandler(BaseHTTPRequestHandler):
    def trusted_host(self):
        return self.headers.get("Host") == f"127.0.0.1:{self.server.server_port}"

    def respond(self, data, content_type, status=200):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if not self.trusted_host():
            self.send_error(403)
            return
        route = unquote(urlsplit(self.path).path).lstrip("/")
        if route == "catalog/catalog.json":
            path = CATALOG / "catalog.json"
        elif route.startswith("catalog/") and route.lower().endswith(".png"):
            path = (CATALOG / route.removeprefix("catalog/")).resolve()
            if not path.is_relative_to(CATALOG):
                self.send_error(404)
                return
        elif route in EDITOR_FILES or not route:
            path = ROOT / (route or "index.html")
        else:
            self.send_error(404)
            return
        if not path.is_file():
            self.send_error(404)
            return
        content_type = "text/javascript" if path.suffix == ".mjs" else mimetypes.guess_type(path)[0]
        self.respond(path.read_bytes(), content_type or "application/octet-stream")

    def do_POST(self):
        report_route = "/api/reports"
        if (not self.trusted_host() or self.headers.get("Origin") !=
                f"http://127.0.0.1:{self.server.server_port}"):
            self.send_error(403)
            return
        if self.path != report_route and not self.path.startswith(report_route + "/"):
            self.send_error(404)
            return
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 0 < size <= MAX_REPORT:
                raise ValueError("Report exceeds the size limit or is empty.")
            payload = json.loads(self.rfile.read(size))
            if not isinstance(payload, dict):
                raise ValueError("Expected a report object.")
            if self.path == report_route:
                report_id = publish_report(payload, self.server.build)
            else:
                report_id = self.path.removeprefix(report_route + "/")
                update_report(report_id, payload)
            self.respond(json.dumps({"id": report_id}).encode(), "application/json")
        except ValueError as error:
            self.respond(json.dumps({"error": str(error)}).encode(), "application/json", 400)
        except OSError:
            self.respond(b'{"error":"Could not write the prefab editor F1 report."}', "application/json", 500)


def open_server(port):
    try:
        return ThreadingHTTPServer(("127.0.0.1", 8765 if port is None else port), EditorHandler)
    except OSError as error:
        if port is not None:
            raise
        print(f"Default port 8765 is unavailable ({error}). Trying an available port.", flush=True)
        return ThreadingHTTPServer(("127.0.0.1", 0), EditorHandler)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, help="choose a specific port, or 0 for an available port")
    parser.add_argument("--open", action="store_true", help="open the editor in the default browser")
    args = parser.parse_args()
    try:
        server = open_server(args.port)
    except OSError as error:
        parser.exit(1, f"Could not start the local prefab editor: {error}\n")
    with server:
        server.build = build_revision()
        url = f"http://127.0.0.1:{server.server_port}"
        print(f"DarkCraft Prefab Builder at {url}", flush=True)
        if args.open:
            webbrowser.open(url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass
