# DarkCraft

A native Windows voxel survival prototype. The first playable build includes first-person movement, block editing, torch blocks and a short-range flashlight.

## Play

From the repository root, launch `out/playable/Release/DarkCraft.exe` if the local build is available. Click to capture the mouse. WASD moves, Space jumps, and Esc releases the mouse. Left click breaks blocks, right click places masonry, and middle click places a torch block. F toggles the flashlight. F1 queues a bug report, F3 toggles expanded diagnostics, and F12 saves a progress screenshot.

## Build and verify

Requires CMake 3.24 or newer and Visual Studio 2022 with the C++ desktop workload.

```powershell
$revision = git rev-parse --short HEAD
cmake -S . -B out/playable -G "Visual Studio 17 2022" -A x64 "-DDARKCRAFT_BUILD=$revision"
cmake --build out/playable --config Release
ctest --test-dir out/playable -C Release --output-on-failure
Start-Process out/playable/Release/DarkCraft.exe
```

Run `DarkCraft.exe --benchmark dev/reports/benchmark/screenshots` for deterministic 1080p views, a one-block jump check, two F1 reports in an isolated folder, and frame statistics.

See [architecture](docs/BLUEPRINT.md), [handoff](docs/HANDOFF.md) and [design](docs/DESIGN.md).

## Hotbar

Hold left click to mine. Mined blocks stack by type. Press 1 through 0 or scroll to select a slot. Right click places a block from the selected stack. A depleted stack clears its slot.
