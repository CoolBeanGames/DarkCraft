# Current handoff

The Windows playtest build is out/sorrow-update/Release/DarkCraft.exe. It includes the Sorrow dimension, oceans, cold biomes, fish, new ores, larger and flat portals, F6 dimension travel and Alt+Enter borderless fullscreen.

Portals require a hollow opening of at least 2 × 3 in either orientation. Right-click the inside of the obsidian frame with the lighter. Step into an upright portal or drop through a flat one. Buildings in already saved chunks are preserved. Older doors can be broken and placed again to select the corrected axis. The thinner cave generation applies to new terrain.

The Sorrow F1 pass adds screenshot attachment chaining, grounded lighter fire, a separate explosion boom, lava melting and vitrification, door orientation and bounded avoidance around lava. The cave-jitter follow-up reproduced moving gravel in a copy of the reported save. The two busiest tracked cells went from 70 changes each to two and zero. The sampled cave stopped moving gravel after about 4.5 seconds. See dev/reports/cave-gravity/REPORT.md. Designer verification and laptop performance are pending.

Build evidence is in dev/reports/sorrow-update/REPORT.md. Schema 2 item data and 96 × 64 texture atlases are regenerated with the build.

## Controller preview

Sorrow Playtest v0.2 is published from d17929c and its original build remains in out/sorrow-update/Release. The separate preview is out/controller-preview/Release/DarkCraft.exe. It adds Windows XInput gameplay and menu controls. All six CTest suites, synthetic pad actions and the title, Overworld and Archive smoke runs passed. The development desktop had no connected pad. Controls and capture evidence are in dev/reports/controller-preview/REPORT.md.

## Controller crafting and husbandry follow-up

The new local build is out/husbandry-preview/Release/DarkCraft.exe. The Windows release and previous controller build remain available. The controller recipe book includes nine starter recipes for 2 × 2 and 3 × 3 crafting. Use RB to open it, the D-pad to browse, A to fill the grid, and Y to craft into storage.

The new build can read old player checkpoints and writes v6 after saving. Use a copy of any world you still plan to open in an older executable. Managed livestock save and restore with the world. The stable content catalog was regenerated for fence gates, shears and milk buckets.

## Night audio and F9 preview

The newest test executable is out/glitch-preview/Release/DarkCraft.exe. F9 toggles the whole-screen effect. The existing ambient drone loops in the dark Overworld and goes silent in daylight. The source voice was verified through a full loop and restart on the development desktop. Capture and timing evidence are in dev/reports/glitch-preview/REPORT.md.

## Mob creator handoff and stronger F9 effect

The separate editor agent can start with docs/MOB_CREATOR_AGENT_PROMPT.md. The current Windows test executable remains at out/glitch-preview/Release/DarkCraft.exe and now includes the stronger F9 effect. Evidence is in dev/reports/glitch-extreme/REPORT.md.

F9 now includes a static loop. The updated build is in out/glitch-preview/Release. See dev/reports/glitch-static/REPORT.md. The block-builder agent handoff is in docs/BLOCK_BUILDER_AGENT_PROMPT.md.

## Android port checkpoint

The Windows baseline d8f1147 remains on codex/first-playable. The separate codex/android-parity branch adds an Android preview and retains the old Windows executable. Player movement, checkpoint format and block actions are shared. The APK has a native Android world picker and a colored terrain viewport. See docs/ANDROID_PORT.md for build instructions and outstanding parity work. The emulator remained offline, so Android runtime and controller input are unverified. The new Windows build passed all test suites and gameplay smoke scenarios.

The follow-up APK is out/android-gameplay-apk/DarkCraft-Android-Preview.apk. It uses the same app ID and signing certificate as the earlier APK. It adds a startup status, textured terrain, inventory and station screens, basic actor drawing, linked realm travel and Android audio. ADB had no ready device, so the reported black screen remains pending device verification. The separate Windows executable is out/android-gameplay-windows/Release/DarkCraft.exe. All six CTest suites and the title, Overworld and interior smoke runs passed.
