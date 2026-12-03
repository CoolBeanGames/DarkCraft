# DarkCraft Block Builder

A standalone browser editor for static, textured DarkCraft blocks. Use Python 3.10+ and a desktop browser with WebGL. The tool has no build step or third-party runtime dependencies.

## Launch

Double-click `tools/block-builder/launch.cmd` on Windows, or run this command from the Block Builder checkout:

```powershell
python tools/block-builder/serve.py --open
```

Keep the server window open while editing. The default loopback port is 8767. Use `--port 0` for a free port. The tool can use the main checkout's schema 2 catalog when launched from the isolated worktree. For another layout, pass `--catalog path/to/assets/catalog`. Catalog records and PNGs are read-only. Custom projects with no catalog reference work without a catalog.

## Author a block

1. Choose **New project**, enter a display name and stable key, and set width, height and depth in block units. The creation dialog starts at 1 × 1 × 1.
2. Add a cuboid and enter its name, dimensions, translation, rotation, scale and optional geometry center in **Transform**. Changes take effect on **Apply transform**. Parts stay at their authored relative positions when the assembly snaps to the floor. Duplicate starts at the same coordinates so you can place the copy precisely. Mirror X reflects the part and its face assignments across the block center.
3. Drag in Perspective to orbit, or choose Front or Top. Scroll to zoom. Toggle Bounds or Tags as needed. Click a face or select its local side from the **Face** panel. Use **Clear selection** or click empty space to deselect.
4. Import a 96 × 64 PNG, choose it in **Texture**, and click an atlas tile or type the pixel rectangle. Set the UV rotation and flips. To copy an existing atlas, first apply a catalog reference under **Project**, then choose **Copy referenced atlas**.
5. Add tag rows with any tag strings. Enable **Outward port** to export the face's position, direction and optional name as a port. Apply the face to update the viewport. Orbit to inspect obscured tags, or choose the face by name.
6. Use **Save / export ZIP** to download the editable manifest, all referenced atlases and a viewport preview. Reopen with **Open ZIP**, or extract the ZIP and use **Open folder** on the directory containing `block.json`. Save the ZIP before switching projects.

## Verify or import

The [format specification](../../docs/BLOCK_BUILDER_FORMAT.md) defines the model and port reconstruction. Run the validator with Node.js 20+:

```powershell
node tools/block-builder/validate.mjs tools/block-builder/samples/port-machine
node tools/block-builder/validate.mjs path/to/export.zip path/to/assets/catalog/catalog.json
node --test tools/block-builder/model.test.mjs
```

The second argument is required for manifests that reference an existing catalog ID.

All three examples are editable using **Open folder** or the buttons in **Examples**. Each folder has its own `textures/atlas.png`.

- [samples/six-face-cube/block.json](samples/six-face-cube/block.json) uses six distinct asymmetric face tiles, a cropped front rectangle and rotated/flipped UVs.
- [samples/rotated-shelf/block.json](samples/rotated-shelf/block.json) uses a smaller three-part grounded shelf, a 22° rotated deck and decorative custom tags.
- [samples/port-machine/block.json](samples/port-machine/block.json) places input on top, fuel at the back and output below.

To reproduce the Chromium test, point `PLAYWRIGHT_MODULE` to Playwright if it is installed outside this checkout. Optionally point `CHROMIUM_PATH` to a compatible Chrome executable. Run `node --test tools/block-builder/browser.test.cjs`. The test starts its own loopback server and records local screenshots, a round-trip ZIP and viewport timings under `dev/evidence/` relative to this tool. See the [handoff](handoff.md) for results.
