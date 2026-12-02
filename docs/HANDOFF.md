# Current handoff

The [Lighting Experiment GitHub prerelease](https://github.com/CoolBeanGames/DarkCraft/releases/tag/lighting-experiment-v0.1) ships three portable Windows x64 ZIPs from `d8cb57e`. They have voxel ambient occlusion plus zero, one, or two baked diffuse reflections. Use the included Lighting Lab launcher for the same editable room and Run Benchmark for the 1080p results. DarkCraft.exe starts the usual overworld. The lab is temporary and leaves the overworld save alone.

All four CTests passed for each build. All three extracted executables passed the room and overworld smoke tests. The second reflection is deliberately weak. The reference Acer still needs a comparison run. Local screenshots and the comparison report live under `dev/reports/lighting-comparison/`. Check `dev/bugs/` at session start. No user reports were present at the start of this milestone.

The recording backend handoff is on `codex/recording-encoder` at `544a765`. The handoff reports a passing standalone FFmpeg/FFprobe harness and documents the top-down BGRA and PCM submission contracts. F2 integration, renderer readback, game audio, and application performance verification are pending. The lighting packages do not contain the encoder.
