# Architecture blueprint

## Current state

Repository bootstrap. The first slice will use a C++20 engine library for deterministic voxel state and camera queries, a Win32/OpenGL executable, and CTest checks that run without graphics.

| Boundary | Owner | Contract |
| --- | --- | --- |
| Voxel world | Engine | Compact material IDs, seeded scene, bounds-safe access and exposed-face extraction |
| Windows shell | Executable | Input, fixed-step movement, presentation, diagnostics and capture |
| Documentation | Project | Design defines intent. Roadmap tracks sequencing. Handoff tracks the verified revision and next step. |

Keep GPU and operating-system types outside voxel state. The first scene fits in one finite volume. Chunk ownership, background streaming, persistence and structural physics are later milestones.
