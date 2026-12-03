# Mob Creator handoff

The standalone editor and `darkcraft.mob/1` pack format are ready for designer review on `codex/mob-creator`, based on DarkCraft `d016c86`. Start with [the format and operator guide](../../docs/MOB_CREATOR_FORMAT.md). Run `node tools/mob-creator/serve.mjs` from the worktree root and open the displayed loopback URL in Edge or Chrome.

The four bundled packs are under [samples](samples). Cinder Sentinel exercises alternating legs, asymmetric face mapping, sockets, equipment and a sword swing. Mossback has unequal fore and hind legs with a diagonal trot. Lantern Wick shows legless hover, and Dusk Kite shows legless flight.

## Verification

- The strict CLI validator accepted all four packs. The model suite passed 11 checks including its benchmark, with malformed references and textures, pack round-trips, scaled and rotated feet, and socket inheritance through walking and attack.
- The Ryzen 5 2600 development desktop evaluated 2,000 timed walk poses after 400 warmup evaluations, with p50/p95/p99 of 0.284/0.434/0.537 ms. A 1440 × 900 Chrome preview run showed 16.70/16.80/16.90 ms frame callback intervals for Mossback after warmup. These measure the desktop editor and pose evaluator.
- Actual editor captures and verification details are in the local `dev/reports/mob-creator/REPORT.md`. Browser export path selection was simulated by the smoke test, which exercised the editor's manifest and atlas writer and reimported the files.
- The project F1 queue had 52 fixed records and one blocked fire screenshot with no separate description. There were no actionable editor reports.

The preview uses affine Canvas face drawing with depth sorting and applies grounded stance targets by translating each leg-chain attachment. At large strides a leg attachment can visibly slide. The exported target calculation can drive constrained IK later. The runtime importer, game item geometry, AI and balance remain the separate integration pass after the format and packs are reviewed.
