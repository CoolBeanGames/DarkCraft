# Parallel agent prompt

Copy this block into a new agent chat.

> Work on DarkCraft at https://github.com/CoolBeanGames/DarkCraft. Fetch origin and create a separate worktree from origin/codex/first-playable on codex/recording-encoder. Record the base SHA. Read AGENTS.md, the project skill, docs/BLUEPRINT.md, docs/HANDOFF.md and docs/DESIGN.md section 11.
>
> Implement a native C++20 Windows FFmpeg backend. Own only src/recording/, tests/recording/ and docs/RECORDING.md. Put a standalone CMake harness in tests/recording/. Leave the shared build, renderer, game loop and shared docs to the primary agent.
>
> Accept top-down game-owned BGRA frames with width, height, stride and monotonic timestamps. Define a separate timestamped PCM contract for the future game mixer. Use bounded nonblocking submission, a dropped-frame counter and asynchronous finalization. Document ownership, timestamp and shutdown rules. Support configurable resolution, FPS and quality or bitrate. Output local fast-start MP4, H.264 and yuv420p, with AAC when game PCM is supplied. Handle missing FFmpeg, encoder failures and low disk space. Capture only game-provided data.
>
> Test with synthetic frames and PCM, ffprobe stream and duration checks, repeated start/stop, missing encoder and queue saturation. Keep media local. Document the API, commands, results and integration points. Commit verified increments and push your branch, then give the primary agent the SHA. The primary agent owns F2 integration and game audio validation.
