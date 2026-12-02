# Architecture blueprint

| Boundary | Paths | Contract |
| --- | --- | --- |
| Material catalog | src/blocks.hpp | Stable byte IDs index shared mass, durability, resistance, tool and held-block bonuses, contact damage, tint, emission and range. Append IDs and preserve their order for save compatibility. |
| Local block state | src/world.hpp, src/world.cpp | Damage and stress overrides are sparse. Untouched blocks use catalog health and zero stress. Removal or material replacement clears the override. No load solver owns stress yet. |
| Hotbar | src/inventory.hpp, src/main.cpp | Ten counted stacks with direct selection and wrapping scroll. Mining awards one block on destruction. Only successful placement consumes one. The game thread owns inventory and voxel edits. |
| Terrain | src/terrain.hpp, src/terrain.cpp | Seeded world-space rules for desert, plains, forest, rolling hills, ridges, caves and three tree forms. Generate 8 × 8 columns from Y −64 through 127. Sea level is 0 and Y 128 is the exclusive ceiling. Tree roots outside a column are considered before writing its canopy. |
| Streaming and storage | src/overworld.hpp, src/overworld.cpp | A single worker generates or reads one requested column at a time. The game thread owns at most 64 resident columns and biases the square four columns ahead in the last travel direction. Unloaded terrain blocks collision and mining until available. |
| Rendering | src/render.hpp, src/render.cpp | Context-local display lists, one per outdoor column. Mesh work is capped at two columns per frame. Edits invalidate the changed column, affected faces and nearby lighting dependencies. World-space coordinates are rebased to the camera column for rendering. |
| Game shell and evidence | src/main.cpp, src/bugs.* | Win32 input and 120 Hz player movement. F1 captures game image and metadata with the correct world ID. Default game opens the overworld. The archive is available through `--interior`. |
| Verification | tests/, --benchmark | Headless world, inventory and streaming tests. The graphics benchmark checks mining and placement, wheel wrap, player checkpoints, one-block jumps and consecutive F1 captures. |

## Persistence

The Windows save root is `%LOCALAPPDATA%/DarkCraft/saves/overworld-7241`. A per-world Windows file handle excludes simultaneous game writers. Each column file has a magic header, version, seed and signed coordinates, followed by 12,288 material bytes and sparse records for health and stress. Lights are derived from the material IDs. Generated data is saved by the worker before publication. Dirty columns checkpoint during play and save before eviction and clean shutdown. Each write replaces a file via a temporary sibling. Bad data raises an error and stays on disk. Position and hotbar checkpoint as a separate file on clean shutdown, so an abrupt process exit can leave player and chunk checkpoints from different times.

## Lighting

Indoor and outdoor rendering share the same ambient baseline, local-light falloff, camera spotlight, and full blackout after 14 blocks of view depth. There is no outdoor sky fill. Lamp lighting is radial vertex shading in this slice. Cached propagation and the selected distant-light experiment remain open.
