"""Loopback server for Block Builder and its optional read-only schema 2 catalog."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlsplit
import webbrowser

HERE = Path(__file__).resolve().parent


class Handler(SimpleHTTPRequestHandler):
    extensions_map = {**SimpleHTTPRequestHandler.extensions_map, ".mjs": "text/javascript"}

    def __init__(self, *args, catalog, **kwargs):
        self.catalog = catalog
        super().__init__(*args, directory=str(HERE), **kwargs)

    def translate_path(self, url):
        request = unquote(urlsplit(url).path)
        root = self.catalog if request.startswith("/catalog/") else HERE
        relative = request.removeprefix("/catalog/") if root == self.catalog else request.lstrip("/")
        path = (root / relative).resolve()
        if path.is_relative_to(root) and (path.is_file() or request == "/"):
            return str(path)
        return str(HERE / "__not_found__")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8767)
    parser.add_argument("--open", action="store_true")
    parser.add_argument("--catalog", type=Path)
    args = parser.parse_args()
    candidates = [HERE.parents[2] / "assets/catalog", HERE.parents[1] / "assets/catalog"]
    catalog = args.catalog or next((p for p in candidates if (p / "catalog.json").is_file()), candidates[-1])
    with ThreadingHTTPServer(("127.0.0.1", args.port), partial(Handler, catalog=catalog.resolve())) as server:
        url = f"http://127.0.0.1:{server.server_port}/"
        print(url, flush=True)
        if args.open:
            webbrowser.open(url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
