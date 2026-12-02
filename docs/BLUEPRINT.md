# Architecture blueprint

| Boundary | Paths | Contract |
| --- | --- | --- |
| Voxel state | src/world.hpp, src/world.cpp | Compact 40 × 16 × 52 material array. Seeded scene. Outside reads as air for meshing and blocks player movement. DDA exposes hit and previous cells. |
| Game shell | src/main.cpp | Win32 input/window, 120 Hz collision, player edits and developer controls. F toggles a prototype camera light. The input state can later consume equipped item state. |
| Rendering | src/render.hpp, src/render.cpp | Generates original 32 px textures and renders exposed faces from OpenGL display lists. Edits rebuild synchronously. Lights use radial vertex falloff and the camera spotlight uses an additive, depth-tested pass. Fog reaches black at 14 units of view depth. |
| Bug capture | src/bugs.hpp, src/bugs.cpp | Saves the game back buffer before swap. Each report has an exclusive directory and atomically published JSON. |
| Verification | tests/world_tests.cpp, --benchmark | CTest covers world invariants. The benchmark checks one-block jump clearance, captures four camera views and exercises F1 twice in a sandboxed output directory. |

Keep platform and GPU types out of the voxel library. Before scaling, move edits to chunk-local meshes and lighting to cached propagation. Recording will consume supplied game frames through an isolated encoder. See PARALLEL.md.

Indoor and overworld rendering must share the same darkness, short blackout range, local-light falloff and flashlight behavior. Exterior scene generation must not introduce a separate sky-light or visibility baseline. Verify parity once outdoor terrain is playable.

## Block state and hotbar

The block catalog lives in src/blocks.hpp. Stable material IDs select shared mass, durability, resistance, tool and held-block bonuses, contact damage, tint and lighting. World owns sparse local overrides for damaged or stressed cells. Untouched cells read catalog health and zero stress. Removing or replacing a material clears its local state. The hotbar owns ten item stacks and selection. Mining pays out one block on destruction, and successful placement consumes one block. These operations stay on the game thread.
