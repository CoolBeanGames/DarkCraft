# Current handoff

Playable Windows source is `966f056`. Launch `out/playable/Release/DarkCraft.exe` for the overworld. `--interior` opens the archive. Tab opens equipment, three inventory rows and the hotbar. Left-drag moves a whole stack. Right-click with an empty cursor lifts half. A click while carrying places one. Drop outside to discard at the player’s feet, then step away and return to recover it. Mining now spawns loose items.

Player save version 2 includes all slots, cursor and pickups. Version 1 hotbars load into their existing positions. The stone pick is in new-world starting inventory. Equipment slots enforce category compatibility. Armor effects, offhand use, crafting, and sources for wearable items are pending.

World, inventory and overworld CTests passed. Win32 smoke input, mined pickups, full-inventory retention, clean restart, and legacy checkpoint loading passed. F1 ran in the archive and overworld. No user reports were present. Local evidence is in `dev/reports/player-inventory/`. The Acer remains untested. [Parallel follow-on prompts](PARALLEL.md) remain available for the encoder and structural prototype.
