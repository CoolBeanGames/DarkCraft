# Current handoff

Title and mining source is c511adc. Launch out/title-update/Release/DarkCraft.exe with its sibling assets folder. Start opens the world picker. New worlds accept a name and numeric seed, with blank seeds generated automatically. The original save shows up as Overworld. Delete moves a confirmed save to deleted-worlds. Both pause-menu quit options save before leaving the world. Mining runs at 75% of the old rate and starts fresh when interrupted. Escape opens Pause, and Options > Graphics contains lighting, view distance and auto-jump. F3 starts the temporary daylight cycle. Hold Shift to sprint or double-tap Space to toggle test flight.

Tab opens inventory and personal crafting. Left-click deposits the carried stack, right-click or drag deposits one per slot, and Shift-click transfers items according to the open station. Chests and deaths scatter contents. Right-click beds for healing and respawn. Furnaces cook ore and glass, and directional hoppers feed the top or rear or extract output from the bottom. New ores appear in freshly generated columns. The bow has zoom and a line-of-sight arrow hit. Passive sheep and cows provide drops.

Use buckets for water and lava sources. Aim dirt, stone or cobblestone at a source to plug it. Supported water flows totaling 140% regenerate a source. Water rescues long falls and slows submerged mining. Hold Space to swim upward. Fire spreads with an obstruction check; burning coal remains lit. The current fluid fixtures are for testing, and oceans are pending.

The external catalog contains 83 blocks and 175 items. Keep its PNG assets with it. The game bundles 15 WAV assets, including the bass and wind loop. F2 integration remains pending.

All six CTest suites, the title smoke and both 1080p game benchmarks passed. A separate title lifecycle test created a seeded world, quit to title, reopened it and quit to Windows. The overworld measured 2.88 ms p99 and the archive 1.74 ms p99 on the desktop. The Acer remains unmeasured. Local evidence is in dev/reports/title-update/final/. No F1 reports were waiting at verification.
