# Current handoff

Terrain Release source is `13e9306`. Launch `out/terrain-release/Release/DarkCraft.exe`. This build is separate because the earlier executable was locked. The normal overworld reuses its existing save. Explore beyond already-generated chunks to find the new slopes, stone and underground patches. Fresh chunks contain 4–16 coal ore blocks. Coal is stackable and non-placeable. Torch crafting is pending.

Sand and gravel fall when unsupported. Exposed dirt can gain grass from a horizontally adjacent exposed grass block within one height level. Mining Stone yields Cobblestone, and mining grass yields Dirt. Previously generated slate deposits remain slate. Simulation uses normal chunk edits and checkpoints.

See the local `dev/reports/noisy-terrain/` report for the latest runtime evidence. Check `dev/bugs/` at session start. No user reports were present at the start of this milestone. The Acer remains untested. [Parallel follow-on prompts](PARALLEL.md) cover the encoder and structural prototype.
