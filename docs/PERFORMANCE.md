# Performance

Development host is Windows 11 Pro 10.0.26100, Ryzen 5 2600, 16 GiB RAM, GTX 1660 SUPER and a 2560 × 1080 display. The Acer Aspire Go 15 remains the 1080p, 60 FPS acceptance target and has yet to be measured.

| Release source | Workload | Average FPS | p50 / p95 / p99 | Working set |
| --- | --- | ---: | --- | ---: |
| 74b1bbb | 1080p render-only, no flashlight | 1675 | 0.55 / 0.79 / 0.90 ms | 96 MiB |
| 995866d | 1080p render-only, flashlight on | 1584 | 0.59 / 0.87 / 1.01 ms | 96 MiB |

Both runs used seed 7241 and 540 timed frames across four fixed camera presets, after warmup and before PNG capture. Swap interval was requested at zero. These measurements cover the finite prototype with no world streaming, active physics or recording. Future runs should track traversal, torch edits, dense structures, storm collapse, combat and capture overhead independently.
