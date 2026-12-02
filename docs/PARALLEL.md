# Parallel agent prompts

Each prompt is a separate agent assignment. Use independent worktrees and keep shared files for integration.

## F2 encoder

> Work on DarkCraft at https://github.com/CoolBeanGames/DarkCraft. Fetch origin and create a separate worktree from origin/codex/first-playable on codex/recording-encoder. Use source revision 787947b as the shared interface baseline and record the actual base SHA. Read AGENTS.md, the project skill, docs/BLUEPRINT.md, docs/HANDOFF.md and docs/DESIGN.md section 11.
>
> Implement a native C++20 Windows FFmpeg backend. Own only src/recording/, tests/recording/ and docs/RECORDING.md. Put a standalone CMake harness in tests/recording/. Leave the shared build, renderer, game loop and shared docs to the primary agent.
>
> Accept top-down game-owned BGRA frames with width, height, stride and monotonic timestamps. Define a separate timestamped PCM contract for the future game mixer. Use bounded nonblocking submission, a dropped-frame counter and asynchronous finalization. Document ownership, timestamp and shutdown rules. Support configurable resolution, FPS and quality or bitrate. Output local fast-start MP4, H.264 and yuv420p, with AAC when game PCM is supplied. Handle missing FFmpeg, encoder failures and low disk space. Capture only game-provided data.
>
> Test with synthetic frames and PCM, ffprobe stream and duration checks, repeated start/stop, missing encoder and queue saturation. Keep media local. Document the API, commands, results and integration points. Commit verified increments and push your branch, then give the primary agent the SHA. The primary agent owns F2 integration and game audio validation.

## Structural solver prototype

> Work in DarkCraft at https://github.com/CoolBeanGames/DarkCraft. Fetch origin and branch from 787947b in an isolated worktree on codex/structural-solver. Read AGENTS.md, docs/BLUEPRINT.md and docs/DESIGN.md section 8.
>
> Own only src/structure/, tests/structure/ and docs/STRUCTURE.md. Implement a headless C++20 structural prototype for a bounded voxel region. Accept coordinates, mass, connection strength, fixed supports and external loads supplied by the caller. Return stress and ordered bond failures plus disconnected components. Grounded terrain stays static. Keep dynamic bodies, persistence, renderer, world edits and shared build files with the primary agent.
>
> Provide a standalone CMake test harness for a supported wall, overloaded cantilever and severed bridge. Verify determinism and bounded work. Describe the approximation and how the primary agent should convert solver results into local World::setStress calls and later detached bodies. Commit each verified increment, push your branch, and report the SHA and test results.

## Read-only content browser

> Work on DarkCraft at https://github.com/CoolBeanGames/DarkCraft. Make an isolated worktree on codex/content-browser from 23eb3b6 on origin/codex/first-playable. Verify the exact base SHA and read AGENTS.md, docs/BLUEPRINT.md and the voxel-game-dev skill.
>
> Own only tools/content-browser/ and its README. Build a standalone browser for assets/catalog/catalog.json schema 2 and its relative 96 × 64 PNG references. Search by stable ID or name and show tools, durability, health and lighting. Leave the game, shared build and exported content with the primary agent.
>
> Check that the catalog loads, PNG references resolve and missing assets have useful errors. Commit and push your branch, then report its SHA and launch instructions.
