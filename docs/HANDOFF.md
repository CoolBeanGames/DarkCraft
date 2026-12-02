# Current handoff

The Windows playtest build is out/sorrow-update/Release/DarkCraft.exe. It includes the Sorrow dimension, oceans, cold biomes, fish, new ores, larger and flat portals, F6 dimension travel and Alt+Enter borderless fullscreen.

Portals require a hollow opening of at least 2 × 3 in either orientation. Right-click the inside of the obsidian frame with the lighter. Step into an upright portal or drop through a flat one. Buildings in already saved chunks are preserved. Older doors can be broken and placed again to select the corrected axis. The thinner cave generation applies to new terrain.

The Sorrow F1 pass adds screenshot attachment chaining, grounded lighter fire, a separate explosion boom, lava melting and vitrification, door orientation and bounded avoidance around lava. The cave-jitter follow-up reproduced moving gravel in a copy of the reported save. The two busiest tracked cells went from 70 changes each to two and zero. The sampled cave stopped moving gravel after about 4.5 seconds. See dev/reports/cave-gravity/REPORT.md. Designer verification and laptop performance are pending.

Build evidence is in dev/reports/sorrow-update/REPORT.md. Schema 2 item data and 96 × 64 texture atlases are regenerated with the build.

## Controller preview

Sorrow Playtest v0.2 is published from d17929c and its original build remains in out/sorrow-update/Release. The separate preview is out/controller-preview/Release/DarkCraft.exe. It adds Windows XInput gameplay and menu controls. All six CTest suites, synthetic pad actions and the title, Overworld and Archive smoke runs passed. The development desktop had no connected pad. Controls and capture evidence are in dev/reports/controller-preview/REPORT.md.
