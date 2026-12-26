# A2 measurements

Times are in cycles. Each bracketed cell gives the mean of four run statistics
followed by their minimum and maximum. The p95 is calculated within each run.
The upper end of each maximum range is the largest observed value.

## Latency by class

| Policy | Traffic | Mean | p95 | Maximum |
| --- | --- | ---: | ---: | ---: |
| fifo | DMA | 185.30 [175.48–190.87] | 329.05 [320.14–337.86] | 1480.90 [598.38–2186.54] |
| priority | DMA | 47.72 [46.51–49.53] | 113.32 [101.40–121.84] | 534.61 [327.29–931.65] |
| fifo | CPU | 192.90 [181.49–197.25] | 340.41 [328.20–366.03] | 1760.41 [1155.17–2329.41] |
| priority | CPU | 213.13 [204.35–219.85] | 374.51 [345.09–396.94] | 1192.96 [883.48–1623.09] |

## Queueing by initiator

Each maximum covers the interval from first submission attempt to bus grant.
CPU queueing includes both fills and posted write-backs.

| Initiator | FIFO mean | Priority mean | FIFO maximum | Priority maximum |
| --- | ---: | ---: | ---: | ---: |
| DMA0 | 160.43 [151.02–165.35] | 23.61 [23.05–24.37] | 1314.11 [561.15–2169.57] | 490.84 [221.72–901.85] |
| CPU0 | 165.71 [154.23–174.00] | 185.34 [179.16–191.42] | 1407.15 [531.76–2143.83] | 848.77 [526.25–1194.98] |
| CPU1 | 166.43 [155.65–170.94] | 184.05 [179.49–190.08] | 1294.34 [484.84–2250.31] | 1085.72 [771.58–1605.59] |
| CPU2 | 166.42 [157.72–170.68] | 186.77 [178.10–196.79] | 1085.59 [548.72–1861.82] | 1020.36 [819.78–1295.34] |
| CPU3 | 166.13 [156.73–173.15] | 184.86 [177.12–192.11] | 1237.71 [503.25–1997.32] | 960.11 [815.72–1117.18] |
| CPU4 | 163.96 [155.13–169.99] | 183.66 [177.22–190.89] | 1435.85 [575.95–2045.18] | 852.29 [694.49–1148.73] |
| CPU5 | 166.09 [156.98–170.57] | 185.13 [181.27–189.22] | 1215.66 [517.24–1922.00] | 890.18 [729.52–1167.31] |
| CPU6 | 164.16 [157.88–170.54] | 186.34 [174.63–193.85] | 907.55 [565.07–1287.46] | 867.20 [605.97–1118.45] |
| CPU7 | 163.53 [154.20–169.54] | 184.25 [175.97–190.82] | 820.59 [573.65–1044.49] | 877.20 [599.88–1035.89] |

## Matched runs

The last column gives the smallest completed fill count among the eight CPUs.
Each row covers 190,000 measured cycles.

| Seed | Policy | Busy (%) | DMA bursts | DMA p95 | CPU fills | CPU p95 | Fewest fills per CPU |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | fifo | 99.57 | 625 | 321.06 | 4942 | 332.27 | 600 |
| 0 | priority | 99.61 | 1185 | 112.84 | 4602 | 384.61 | 558 |
| 1 | fifo | 99.64 | 629 | 337.86 | 4911 | 335.12 | 597 |
| 1 | priority | 99.58 | 1211 | 117.18 | 4787 | 371.39 | 588 |
| 2 | fifo | 99.59 | 640 | 337.15 | 4902 | 366.03 | 597 |
| 2 | priority | 99.60 | 1185 | 121.84 | 4563 | 396.94 | 557 |
| 3 | fifo | 99.53 | 668 | 320.14 | 5269 | 328.20 | 647 |
| 3 | priority | 99.52 | 1210 | 101.40 | 4861 | 345.09 | 597 |
