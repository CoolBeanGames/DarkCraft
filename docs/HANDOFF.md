# Current handoff

Release source is `31d0ac6`. Launch `out/reach-release/Release/DarkCraft.exe`. The game uses its normal overworld save.

Mining reaches 9 blocks and placement reaches 6. Torch light spreads 9 blocks, cyan growth 8, and the flashlight fades out at 16. Normal terrain blacks out by 14 blocks. Resident illuminated faces fade out by 42; the world streaming window sets the practical limit. Depth testing and face-to-source visibility keep walls and terrain from revealing hidden lights.

Right-drag with a carried stack places one item per compatible slot per gesture. Fast moves cross intermediate slots. The five-slot example ends at 1, 1, 1, 1, 2 with an empty cursor. Ordinary empty-cursor right click still splits a stack.

All three CTests passed. The overworld smoke checks 8.5-block mining, placement limits, the inventory example and distant lighting with and without intervening terrain. Archive and overworld benchmark evidence is local under `dev/reports/long-reach/`. Check `dev/bugs/` at session start. No user reports were present at the start of this milestone. The Acer remains untested.
