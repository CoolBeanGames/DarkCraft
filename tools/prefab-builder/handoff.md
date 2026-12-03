# Prefab Builder handoff

December 2, 2026. The editor branch builds on `9411a33` from `origin/codex/first-playable`. All tracked changes live under `tools/prefab-builder/`. Launch with `launch.cmd` or `python tools/prefab-builder/serve.py --open`.

## Verified

- Windows launcher follow-up. Reproduced `WinError 10013` when binding the fixed port 8765. Ran the repaired `launch.cmd`, observed it open the default browser and load the catalog on fallback port 58929, then ran all nine automated checks against that same server. The regenerated 1080p evidence measured 10.7 ms p99 for orbit plus readback and 76.9 ms p99 for full mesh builds plus uploads.

- Eight model tests passed. They cover catalog PNG dimensions, a full cube and shared-face culling, timber panel and UV orientation, stairs, fence connections, glass and liquid, signed coordinates with stable IDs, transactional snapping, and voxel picking.
- Headless Chrome drove palette search, placement, erasing, undo, chest allow and deny selection, opposing socket snap, export, re-open, orbit, pan, zoom, and F1. It checked that both annotated and note-free captures persist with unique IDs and that annotations preserve the original PNG. The server module compiled with Python.
- Reviewed [cabin viewport](dev/evidence/editor.png) and [F1 annotation preview](dev/evidence/f1-preview.png). These are local 1440 × 900 Chromium captures with the checked-in catalog and the built-in Wayfarer cabin.
- Benchmark on the Windows development host with Chrome, ANGLE D3D11, and the GTX 1660 SUPER. The 1920 × 1080 synthetic orbit fixture has 4,400 cells including 400 glass blocks. After warmup, draw plus synchronous single-pixel readback measured **2.7 / 9.9 / 10.4 ms** p50 / p95 / p99 over 60 frames. Ten full mesh builds plus buffer uploads measured **33.4 / 90.5 / 90.5 ms**. The reference Acer remains unmeasured. Large edit batches may visibly pause while rebuilding. Raw results are in [benchmark.json](dev/evidence/benchmark.json).

## Integration and queue

The versioned prefab JSON is an authoring handoff for an agent to encode in game source. The game requires no prefab runtime dependency. Geometry approximations, orientation scope, room socket offsets and chest loot rule precedence are recorded in the README. When the native renderer changes its block rules, refresh `geometry.json` from the new source revision and repeat the material checks.

The local builder queue contains synthetic browser verification reports. Keep them separate from designer reports when triaging. The main game's F1 queue was reviewed before development. Its gameplay requests and report entries remain with the main game workstream.
