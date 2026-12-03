# DarkCraft Prefab Builder

A standalone local 3D editor for authoring houses, dungeon rooms, and other structures. It reads DarkCraft's checked-in catalog and runs independently of the game, its saves, and its F1 queue.

## Launch

From the DarkCraft checkout, double-click **tools/prefab-builder/launch.cmd** on Windows. The launcher starts the local editor and opens it in your default browser. Keep the launcher window open while editing. Use Python 3.10+ and a desktop browser with WebGL enabled.

From a terminal at the repository root:

```powershell
python tools/prefab-builder/serve.py --open
```

The editor tries `http://127.0.0.1:8765` and automatically picks an available port if Windows rejects that address. The launcher prints the actual URL and keeps startup errors visible. The server binds to loopback. Keep the tool in the repository layout so it can find `assets/catalog/catalog.json` and its relative PNGs. Python, the browser, and the checked-in assets suffice to run it.

## Build and assemble

- Search the palette by block name or numeric ID. Click or drag with **Place** or **Erase**. In the normal 3D view, Place adds a block beside the targeted face. On open grid space it builds at **Build Y**. Erase removes the targeted cell.
- Right-drag to orbit. Middle-drag or Shift-drag to pan. Scroll to zoom. Press **F** to frame the prefab. **Paint layer only** makes the selected Y layer the editing target and allows replacing existing cells at that layer. **Hide above** reveals interiors. Undo and redo cover edits and whole paint gestures.
- Choose **Inspect** and click a chest. Open **Edit chest loot rules**, search the item catalog, and set Allow, Deny, or both. The intended authored game behavior is to start with the randomized loot pool, intersect it with a nonempty allowlist, then subtract the denylist. Rules apply per chest cell.
- Choose **Socket**, enter a name and an outward direction, then click the opening's anchor cell. The anchor represents the first empty doorway cell at the edge of the room. Make one for each opening you want to connect. Export the rooms separately, open one, and use **Snap another prefab**. Choose opposed sockets. The tool translates the incoming room and its metadata so the paired anchors are adjacent. A snap consumes the chosen sockets and rejects overlapping blocks. Author sockets with the intended compass orientation because snapping currently preserves the incoming room's orientation.
- **Export JSON** downloads the current prefab. **Open JSON** reloads it for editing. Export before closing or switching prefabs. The Example button loads an editable cabin.
- Press **F1** or choose **F1 Report**. The current viewport PNG is saved immediately. The optional note editor supports freehand drawing and text and stores an annotated copy on save. Closing the dialog retains the initial report.

## Prefab contract for game implementation

A prefab is a statement of intended authored content. Give the implementing agent the current JSON path and use it as the source when encoding or re-encoding the structure in DarkCraft source.

```json
{
  "format": "darkcraft-prefab",
  "version": 1,
  "catalogSchema": 2,
  "catalogRevision": "9411a33",
  "geometrySchema": 1,
  "name": "Entry room",
  "axes": {"x": "east", "y": "up", "z": "south"},
  "blocks": [[0, 0, 0, 26], [1, 0, 0, 4], [0, 1, 0, 18]],
  "chests": [{"at": [0, 1, 0], "allow": [1], "deny": []}],
  "sockets": [{"name": "North entry", "at": [0, 1, -1], "facing": "north"}]
}
```

- `blocks` contains sorted `[x, y, z, blockId]` rows. Coordinates are signed local cell minima in the range −128 to 127 per axis. The in-game author picks the structure's placement origin and offsets each row from it. Omitted cells are air ID 0. If an authored room needs explicit terrain clearing, implement it separately for the chosen footprint.
- Apply the exact block IDs, including door and bed parts and wall-torch variants. Orientations stored in specific block IDs remain intact. Fixed-orientation preview geometry follows the reference game's axes.
- `chests` refers to placed block 18 at `at`. Resolve the two lists against **item IDs** from the same catalog. An empty allowlist means the default loot pool. Deny takes priority even if an ID appears in both lists. Loot rolls, stack sizes, progression, and game-state behavior belong to the game's implementation.
- `sockets` contains named positions and outward directions (`north` −Z, `south` +Z, `east` +X, `west` −X, `up` +Y, `down` −Y). Snap uses `current.at + outward - incoming.at` as the translated room offset. Use these records as authoring hints when encoding a room graph.

## Preview geometry contract

[`geometry.json`](geometry.json) is version 1 and references the game's `src/render.cpp` and `World::exposedFaces` rules at `9411a33`. The catalog remains schema 2. Its relative PNG paths resolve to 96 × 64 atlases. Each face uses a 32 × 32 panel and nearest-neighbor sampling. The top row is front (−Z), top (+Y), back (+Z). The bottom row is bottom (−Y), left (−X), right (+X).

The sidecar holds per-face normals, unit corners, atlas panel, UV orientation, and shade. Per-block ID overrides provide normalized box bounds `[minX,minY,minZ,maxX,maxY,maxZ]`, orientation labels, blend alpha and tint, solid classification, and dynamic shape data. Named mesh rules cover stair treads, solid-neighbor fence rails, camera-facing plant blades, and liquid height and shared-face behavior. The reference branch uses a fixed pane orientation and separate ladder rails and rungs. Hopper output routing is game station state. Boxes inherit the six directional UV mappings. The editor uses consistent neutral lighting for design work.

For a future native export, emit the sidecar from the owning mesh definitions with the catalog revision, stable block-ID overrides, per-part geometry and per-face UVs, blend/cull settings, state and orientation defaults, and explicit adjacent-material predicates. Keep native IDs authoritative when renderer definitions change. Increment the geometry schema if the rule vocabulary or field semantics change.

## Verification and reports

```powershell
node --test tools/prefab-builder/model.test.mjs
node --test tools/prefab-builder/browser.test.cjs
```

The model tests require Node.js 20+. The browser test uses Playwright and compatible Chromium. Set `PLAYWRIGHT_MODULE` to an existing Playwright module path and optionally set `CHROMIUM_PATH` to a local Chrome executable. The test starts its own loopback server unless `PREFAB_URL` points to a running editor. It writes screenshots and benchmark output to `tools/prefab-builder/dev/evidence/`.

Read and triage only `tools/prefab-builder/dev/bugs/*/report.json` for this tool. The original screenshot, optional annotated PNG, editing context, build revision, and status are in that queue. The game keeps its own reports under the repository's `dev/bugs/`.

See [handoff.md](handoff.md) for the verified build and performance measurements.
