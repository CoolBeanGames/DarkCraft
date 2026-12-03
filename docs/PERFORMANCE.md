# Performance

Development host is Windows 11 Pro 10.0.26100, Ryzen 5 2600, 16 GiB RAM, GTX 1660 SUPER and a 2560 × 1080 display. The Acer Aspire Go 15 remains the 1080p, 60 FPS acceptance target and has yet to be measured.

| Release source | Workload | Average FPS | p50 / p95 / p99 | Working set |
| --- | --- | ---: | --- | ---: |
| 74b1bbb | Archive, no flashlight | 1675 | 0.55 / 0.79 / 0.90 ms | 96 MiB |
| 995866d | Archive, flashlight on | 1584 | 0.59 / 0.87 / 1.01 ms | 96 MiB |
| 787947b | Archive with hotbar, flashlight on | 1460 | 0.67 / 0.82 / 0.99 ms | 97 MiB |
| 787947b | Overworld, 64 resident columns, flashlight on | 1032 | 0.95 / 1.10 / 1.32 ms | 106 MiB |

Runs used seed 7241, 1920 × 1080 and 540 timed frames across four fixed camera presets after warmup and before PNG capture. Swap interval was requested at zero. The overworld render sample starts after the first resident window is filled. The headless overworld test separately covers chunk generation, travel, eviction, reload and corruption handling. The game does not yet report frame-time percentiles during cold streaming. Keep future recording, structural workloads and continuous traversal as separate measurements.

Inventory Release `966f056` used the same warmed 1080p protocol. Overworld measured 1012 FPS, 0.97 / 1.14 / 1.34 ms at p50 / p95 / p99, and 106 MiB. Archive measured 1409 FPS, 0.68 / 0.92 / 1.15 ms, and 97 MiB. The timed sample covers normal world rendering with the hotbar. Menu and two-drop captures run after the timed sample.

Terrain Release `13e9306` measured 722 FPS, 1.28 / 1.82 / 2.51 ms at p50 / p95 / p99, and 124 MiB at 1080p with 64 fresh columns. The terrain and benchmark lighting differ from the previous warmed sample, which recorded 1.34 ms p99. Growing terrain complexity needs a cold streaming and reference Acer comparison.

Reach Release `31d0ac6` measured 872 FPS, 1.13 / 1.29 / 1.43 ms at p50 / p95 / p99, and 109 MiB at 1080p with 64 resident columns. The distant-light pixel checks run after the timing sample. Cold streaming and the Acer remain unmeasured.

Lighting Release `d8cb57e`, 1080p on the development host. The fixed lab camera benchmark measured p99 of 1.26, 1.72 and 1.72 ms for zero, one and two bounces. Separately, eight room mesh rebuilds averaged 8.89, 10.97 and 13.45 ms. Single-run overworld p99 was 1.96, 2.10 and 1.50 ms respectively. These desktop results leave the laptop and continuous streaming unmeasured.

Survival Release `847b3e2`, 1080p Nice lighting and Low view distance on the GTX 1660 SUPER. The fixed overworld camera run measured 819 FPS, 1.16 / 1.54 / 1.77 ms at p50 / p95 / p99 and 104 MiB working set. The separate archive sample measured 4.30 ms p99. The daylight capture confirms a 144-column resident window on Low after the timed sample. Sustained High view and Acer performance remain unmeasured.

World systems Release 17af6bc measured 599 FPS, 1.60 / 2.13 / 2.42 ms p50 / p95 / p99 and 112 MiB in the desktop 1080p warmed overworld with Nice lighting and 64 resident columns. The archive measured 1291 FPS, 0.74 / 1.00 / 1.16 ms and 96 MiB. Fluid and animal fixtures were captured after timing. Large fluid workloads, sustained streaming and the reference Acer are unmeasured.

Title and mining Release c511adc passed both 1080p benchmarks on the desktop. The warmed 64-column overworld measured 549 FPS and 1.75 / 2.31 / 2.88 ms at p50 / p95 / p99 with 132 MiB working set. The archive measured 892 FPS and 1.10 / 1.53 / 1.74 ms with 96 MiB working set. The Acer remains unmeasured.

World feel Release 23eb3b6 passed both desktop 1080p runs. The warmed 64-column overworld measured 689 FPS and 1.43 / 1.67 / 1.78 ms at p50 / p95 / p99, with 112 MiB working set. The archive measured 1009 FPS and 1.00 / 1.38 / 1.60 ms, with 99 MiB working set. Sustained High-view streaming and large active fluid workloads on the Acer are still unmeasured.

Creative Release 274c8a0 passed the 1080p overworld and archive smoke runs. The warmed 64-column desktop overworld measured 703 FPS and 1.39 / 1.72 / 1.94 ms p50 / p95 / p99, with 111 MiB working set. The archive measured 973 FPS and 1.01 / 1.46 / 1.67 ms, with 97 MiB working set. Laptop performance remains unmeasured.

F1 queue Release 168b1d5 measured 595 FPS and 1.62 / 2.14 / 2.41 ms at p50 / p95 / p99 for the warmed, 64-column desktop overworld. Working set was 111 MiB. The archive measured 926 FPS and 1.08 / 1.46 / 1.76 ms, with 99 MiB. The laptop remains unmeasured.

F1 follow-up Release 0c79585 measured 584 FPS and 1.69 / 2.08 / 2.38 ms desktop p50 / p95 / p99 at 1080p with 64 resident columns and 110 MiB working set. The archive measured 999 FPS and 0.97 / 1.40 / 1.56 ms, with 99 MiB. The Acer and sustained traversal remain unmeasured.

Sorrow playtest Release measured 702 FPS and 1.41 / 1.58 / 1.74 ms p50 / p95 / p99 in a fresh warmed 1080p Overworld run with Nice lighting, seed 7241, 64 resident columns and 109 MiB. The archive measured 1114 FPS and 0.84 / 1.19 / 1.38 ms with 99 MiB. The portal transitions and screenshot fixtures ran after timing. The Acer and the reported Fancy-lighting cave remain unmeasured.

Controller and husbandry preview 3f44820 measured 560 FPS and 1.78 / 2.28 / 2.52 ms p50 / p95 / p99 in the warmed desktop 1080p Overworld with Nice lighting, seed 7241, 64 resident columns and 108 MiB. The Archive measured 1113 FPS and 0.86 / 1.20 / 1.31 ms with 99 MiB. Laptop performance and live controller pacing remain unmeasured.

Night ambience and F9 build eddf0b1 measured 693 FPS and 1.42 / 1.66 / 1.78 ms p50 / p95 / p99 in the warmed 1080p desktop Overworld at Nice lighting with seed 7241, 64 resident columns, and 108 MiB. The archive measured 1142 FPS and 0.84 / 1.17 / 1.41 ms with 99 MiB. The glitch capture ran outside the timed interval. Laptop performance remains unmeasured.
