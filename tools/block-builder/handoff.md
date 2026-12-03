# Block Builder handoff

The isolated branch is `codex/block-builder` and starts from Prefab Builder revision `7095c5b8994993a43d3b35139d16372c66ea0bc2`. Launch with [launch.cmd](launch.cmd). The face table and projection follow the prefab implementation. See [README.md](README.md) for authoring and [BLOCK_BUILDER_FORMAT.md](../../docs/BLOCK_BUILDER_FORMAT.md) for importer reconstruction.

## Verification

The format, validator and sample packs are in commit `ee6298c`.

- Seven model tests passed. They cover assembly grounding after translation, scale and rotation, rotated-corner and envelope rejection, mirrored transforms, quaternion round trips, asymmetric UV mapping, strict metadata and path validation, and reimport of all three sample packages in a temporary workspace containing only package files.
- One Chromium workflow passed. It covered project creation, duplication, rejected transform/envelope edits, face picking, asymmetric rendered pixel probes, texture import, exact custom tag retention, marked outward ports, ZIP export including a preview PNG, and reopening the ZIP in a fresh browser context. Python's standard ZIP reader independently checked every exported entry. The Python server passed compilation.
- Reviewed [port machine](dev/evidence/port-machine.png) and [rotated shelf](dev/evidence/rotated-shelf.png) screenshots from the actual editor at 1440 × 1000. The evidence is local and ignored by Git.
- Desktop viewport benchmark with Chrome, ANGLE D3D11 and GTX 1660 SUPER. The 875 × 808 WebGL viewport displayed three cuboids and the atlas, envelope and tag overlay. After 20 warm-up iterations, 60 zoom-triggered draws plus a synchronous pixel readback measured 1.8 / 3.0 / 3.3 ms at p50 / p95 / p99. See [benchmark.json](dev/evidence/benchmark.json). Acer performance remains unmeasured.

The main F1 queue contained gameplay reports and one existing blocked screenshot-only record, 1796235608012-0. No in-scope block-editor report was pending. The format and sample packages are ready for the separate importer patch, which will own collision, placement, connection rules and block behavior.
