# Current handoff

Playable Windows source is `787947b`. Launch `out/playable/Release/DarkCraft.exe` for the streamed overworld. `--interior` opens the archive. Controls and Windows save location are in the root README. The block catalog and ten-slot hotbar were pushed before overworld work as `9d303ab`.

World, inventory and streaming CTests passed. The overworld and archive graphics runs passed. The overworld graphics run verifies mining, stack depletion, number and wheel dispatch, player checkpoint replacement, jumping and F1 captures. The streaming test verified a four-column lead, a 64-column cap, edits and sparse state after eviction and process restart, and safe rejection of a corrupt save.

Check `dev/bugs/` at session start. No user reports were present during this work. Evidence is local under `dev/reports/streamed-overworld/`.

The reference Acer remains untested. Water generation, tool items, structural stress solving and F2 recording are pending. Copy-ready prompts for the isolated encoder and structural prototype are in [PARALLEL.md](PARALLEL.md).
