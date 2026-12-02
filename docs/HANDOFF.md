# Current handoff

World feel source is 23eb3b6. Launch out/world-feel/Release/DarkCraft.exe with its sibling assets folder. Start opens the restyled world picker. Existing saves are preserved. New worlds accept numeric and word seeds, and the start site checks for nearby walkable terrain. F1 saves the current frame and prompts for an optional description.

Sand, gravel and liquids run on a shared 150 ms tick. Gravity prefers down and then a downward diagonal. Loose pickups attempt to move out of an occupied cell. Fresh chunks move seeded water springs and underground lava away from spawn. Fluid side faces connect different flow heights. Eyes below water get a blue tint. Fire cannot be collected, burns flammables, and normally expires. Burning coal stays lit. Mobs take fire, lava and fall damage.

Two-block beds have half-block height and require both positions and their supports. Tool slots show remaining uses. Mining cracks step at 25%, 50% and 75% and reset on release. Shift-click commits whole stacks only. Leaves decay on individually staggered delays. The monster receives stronger upward knockback, flashes white and falls before turning to smoke. Sheep and cows have distinct placeholder models, sounds and drops.

The schema 2 catalog and all entity placeholders use 96 × 64 sheets. See BLUEPRINT.md for the six 32-pixel panels and future entity UV mapping. The new audio files cover sheep, monsters and terrain footsteps. F2 integration remains pending.

All six CTest suites plus title, overworld and archive smoke runs passed. A live Win32 test created and reopened a word-seeded world and saved a multiline F1 note and PNG. The warmed 1080p desktop p99 was 1.78 ms in the overworld and 1.60 ms in the archive. Acer performance and hands-on sound balance are unverified. Local evidence is under dev/reports/world-feel/final/.
