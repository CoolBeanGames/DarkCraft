# Current handoff

Survival source is `847b3e2`. Launch `out/survival/Release/DarkCraft.exe`. Esc opens Pause > Options > Graphics. Lighting grades are Basic, Nice, Pretty and Fancy. Low, Medium and High select 64, 144 and 256 resident columns. F3 starts the temporary endgame day cycle, and F4 toggles diagnostics. Daytime uses broader visibility and suppresses the flashlight.

Tab opens 2 × 2 crafting. A right-click on tables, doors, chests and furnaces takes priority over placement. The 3 × 3 table unlocks structures and wooden and stone tools. Chests store 40 stacks and paired chests show both halves. Furnaces persist their contents and fuel state in player save v3. The v1 and v2 migrations remain supported. Stairs and ladders use a fixed orientation. Basic melee, timed tool-aware mining, hearts, a taller single-block jump and fall damage are live.

Five CTest suites and the overworld and archive smoke tests passed. The desktop warmed 1080p overworld measured 1.77 ms p99. The Acer, sustained High view performance and longer combat play remain unmeasured. Evidence is in `dev/reports/survival-update/`. Check `dev/bugs/` at session start.

The bass-and-light-wind preview is a standalone local asset under `dev/audio/`. The prior lighting prerelease and the separate F2 encoder branch remain available. F2 integration is pending.
