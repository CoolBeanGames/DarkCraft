# DarkCraft

A native Windows voxel survival prototype. The game opens in a permanently dark overworld with streamed desert, plains and forest terrain, mountains, caves and trees. The original archive is available through `--interior`.

## Play

Launch `out/playable/Release/DarkCraft.exe` and choose Start. Select an existing world or create one with a name and a seed made of words or numbers. Leave the seed blank for a generated seed. Delete moves the selected save into the recovery folder after confirmation. Click in the world to capture the mouse. WASD moves, Space jumps, and Esc opens Pause. Quit to title and Quit to Windows both save the active world. Hold left click to mine and release it to reset the active mining progress. Press **1 through 0** or scroll to choose a hotbar slot. Right click places a block from the selected stack. Mined blocks drop into the world. Walk over blocks and tools to collect them. Depleted hotbar slots clear. A new overworld starts with slate, timber, torches and a stone pick.

Press F to toggle the flashlight, F1 to capture a bug report and enter an optional description, F3 to toggle the test day cycle, F4 to toggle creative mode, F5 to toggle expanded diagnostics, or F12 to save a screenshot. Overworld chunks and your player checkpoint are stored under `%LOCALAPPDATA%/DarkCraft/saves/overworld-7241`.

Press **Tab** to open or close the inventory. Drag a stack between slots to move it. Right-click a stack with an empty cursor to take half, rounded up. While carrying a stack, left-click to move the whole stack or right-click to place one item. Shift-click to transfer compatible items between the hotbar, storage or an open station. Drop or click outside the panel to throw the whole carried stack at your feet. Step away and return to collect it again.

## Build and verify

Requires CMake 3.24 or newer and Visual Studio 2022 with the C++ desktop workload.

```powershell
$revision = git rev-parse --short HEAD
cmake -S . -B out/playable -G "Visual Studio 17 2022" -A x64 "-DDARKCRAFT_BUILD=$revision"
cmake --build out/playable --config Release
ctest --test-dir out/playable -C Release --output-on-failure
Start-Process out/playable/Release/DarkCraft.exe
```

Run `DarkCraft.exe --benchmark dev/reports/benchmark/screenshots` for an isolated 1080p overworld smoke test, screenshots and frame statistics. Use `--benchmark-interior` for the archive.

See [architecture](docs/BLUEPRINT.md), [handoff](docs/HANDOFF.md) and [design](docs/DESIGN.md).

Newly explored terrain has rougher slopes, variable dirt and rock layers, and coal veins. Sand and gravel fall when unsupported. Mining Stone gives Cobblestone, and mining coal ore gives non-placeable Coal. Previously saved chunks keep their existing terrain and edits.

While carrying a stack, hold right-click and sweep across compatible inventory slots to place one item in each slot. Mining reaches 9 blocks. Lit terrain can be seen farther away when its chunk is loaded.

The experimental Windows lighting builds share the same source. Configure DARKCRAFT_BOUNCES as 0, 1, or 2 and enable DARKCRAFT_PORTABLE for static MSVC runtime linking. Use the included Lighting Lab launcher for a repeatable scene with the flashlight off. The benchmark launcher saves timing and screenshots beside the executable.

## Survival update

- Escape opens Pause. Options > Graphics has Basic, Nice, Pretty and Fancy lighting, and Low, Medium and High view distance. F3 is the temporary day cycle test and starts in daylight.
- Tab opens personal 2 Ã— 2 crafting. Place and right-click a crafting table for 3 Ã— 3. Right-click also opens chests and furnaces or toggles doors. A pair of neighboring chests shares an 80-slot view.
- Click the result to craft. Coordinates start in the top-left corner at (1,1). Logs in one cell make planks, two vertical planks make sticks, four planks make a table, Coal or Charcoal above a stick makes torches, and four Cobblestone make stone bricks.
- In 3 Ã— 3, use eight planks around an empty center for a chest or eight Cobblestone for a furnace. Use two full columns of planks for doors, an H of sticks for ladders, and a three-step triangle of wood planks or stone materials for stairs. Wooden and stone tools use the familiar head-and-stick patterns.
- Hold left-click to mine or swing. Use Axes for wood, Picks for stone, and Shovels for dirt and loose materials. Coal ore needs a Stone Pick. Falling four blocks costs one heart, with another heart per additional block.


## World systems

Hold Shift to sprint. In creative mode, double-tap Space to toggle flight. Tab opens the creative catalog, and dragging an entry to the hotbar gives you an infinite supply until you return to survival. Auto-jump is available in Graphics options. In water, hold Space to swim upward and release it to sink. Water prevents fall damage, and mining while submerged takes twice as long.

Use a bucket to collect and place a liquid source. Aim dirt, stone or cobblestone at a source to plug it. To refill an open corner of a 2 × 2 water basin, surround it with at least two side-adjacent sources. Smelt wet sand to dry it, then smelt it again for glass.

The Windows build expects its sibling assets folder. Run DarkCraft.exe --export-content assets/catalog from the repository root to regenerate the external item and block JSON and its textures.
