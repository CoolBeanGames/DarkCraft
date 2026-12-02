---
name: voxel-game-dev
description: Required workflow for implementing, testing, benchmarking and delivering DarkCraft, the native voxel survival game.
---

Read root AGENTS.md, docs/DESIGN.md, docs/BLUEPRINT.md, docs/ROADMAP.md, docs/HANDOFF.md, docs/PERFORMANCE.md and docs/BUGS.md. Before starting any DarkCraft change, enumerate dev/bugs/**/report.json and review new or open F1 descriptions and screenshots. Treat F1 descriptions as incoming bug reports or change requests. Triage them, prioritize crashes, data loss and performance regressions, and work through the actionable queue. Record the status and verification evidence or specific blocker. Preserve report history and separate a developer fix from designer verification.

Use native C++ and CMake with compact voxel storage and bounded work. Prefer systemic gameplay and original assets. Keep render, streaming, simulation and physics budgets separate as those systems land. Review regressions against repeatable scenes. Record hardware, build, seed, settings, frame percentiles and memory as available. The target is 60 FPS at 1080p on the reference Acer.

Split changes into logical, reversible modules. Keep docs/BLUEPRINT.md current with ownership, interfaces, invariants and integration boundaries. For safely parallel work, prepare a copy-ready agent prompt naming the base revision, isolated worktree or branch, owned paths, interfaces, tests and integration steps. Let the designer launch those agents. Commit each verified increment and push to the configured GitHub remote when authorized for the project, using an isolated branch and preserving unrelated work. Keep generated builds, captures, recordings and private logs out of Git.

Build and run, test applicable behavior, benchmark, and capture screenshots of the actual build in an end-of-work report. Use a diagnostic view for engine work when helpful. Save local Markdown reports with relative captures, captions, build, scene, settings and capture time. Show evidence in the final response when possible. Record missing verification explicitly. Update the handoff and bug queue. Maintain F1 bug capture and F2 game-only recording as specified in the design once implemented.

Regenerate and commit assets/catalog/catalog.json and its PNGs whenever an item, block, ore, or texture changes. Run the built game with --export-content assets/catalog from the repository root. Verify stable IDs, texture references and packaged assets. The native definitions remain authoritative.


Texture atlases are 96 × 64. Each face is 32 × 32. Use front, top, back across the first row and bottom, left, right across the second. Keep entity artwork at the same size and record its model UV mapping in docs/BLUEPRINT.md.

At delivery, retain only the newest verified build folder. After verification, resolve older generated build paths within the repository before deleting them. Preserve source worktrees, saves, reports, screenshots, recordings and tooling.

When reviewing F1 evidence, open the annotated PNG first when present. The original screenshot remains available through original_screenshot or screenshot.png in the report directory.
