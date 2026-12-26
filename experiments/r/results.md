# R measurements

All latencies are in bus cycles. Headroom is 40 minus the largest seed p95.
A pass requires at least two cycles of headroom. The last two columns use
individual bursts pooled across seeds. The default build saved summary statistics only.

| µs/cycle | Policy | Slots | p95 seed 0 | p95 seed 1 | p95 seed 2 | Headroom | Pass | Pooled p95 | Within 40 |
| ---: | --- | ---: | ---: | ---: | ---: | ---: | --- | ---: | ---: |
| 100 | priority | 6 | 104.45 | 98.77 | 92.08 | -64.45 | no | — | — |
| 100 | priority | 7 | 84.06 | 95.39 | 103.57 | -63.57 | no | — | — |
| 100 | priority | 13 | 82.49 | 79.72 | 84.62 | -44.62 | no | — | — |
| 1250 | priority | 1 | 90.43 | 103.50 | 94.25 | -63.50 | no | 97.93 | 38/151 (25.2%) |
| 1250 | priority | 2 | 96.68 | 95.87 | 87.68 | -56.68 | no | 89.27 | 70/161 (43.5%) |
| 1250 | priority | 3 | 73.32 | 103.16 | 97.29 | -63.16 | no | 76.60 | 105/170 (61.8%) |
| 1250 | priority | 4 | 68.64 | 67.63 | 64.28 | -28.64 | no | 67.63 | 141/178 (79.2%) |
| 1250 | priority | 5 | 44.42 | 59.34 | 52.75 | -19.34 | no | 55.81 | 166/186 (89.2%) |
| 1250 | priority | 6 | 52.11 | 41.19 | 34.97 | -12.11 | no | 41.19 | 178/188 (94.7%) |
| 1250 | priority | 7 | 36.16 | 37.55 | 34.77 | +2.45 | yes | 36.79 | 186/190 (97.9%) |
| 1250 | fifo | 7 | 123.86 | 126.61 | 106.16 | -86.61 | no | 114.67 | 44/146 (30.1%) |
| 1250 | rr | 7 | 84.36 | 98.17 | 104.00 | -64.00 | no | 92.26 | 71/161 (44.1%) |

## DMA latency components

These are unweighted means of the three seed means. Admission starts at
the attempt to submit. Residence ends at grant. Service ends at completion.
Components may differ from the total by rounding.

| µs/cycle | Policy | Slots | Bursts by seed | Admission | Residence | Service | Total |
| ---: | --- | ---: | --- | ---: | ---: | ---: | ---: |
| 100 | priority | 6 | 1228, 1244, 1254 | 3.49 | 14.58 | 24.26 | 42.33 |
| 100 | priority | 7 | 1284, 1237, 1223 | 1.37 | 14.40 | 25.37 | 41.13 |
| 100 | priority | 13 | 1287, 1300, 1258 | 0.00 | 13.09 | 24.31 | 37.41 |
| 1250 | priority | 1 | 51, 49, 51 | 25.95 | 15.30 | 17.19 | 58.44 |
| 1250 | priority | 2 | 55, 53, 53 | 18.37 | 13.56 | 17.08 | 49.01 |
| 1250 | priority | 3 | 59, 55, 56 | 10.64 | 12.08 | 17.29 | 40.01 |
| 1250 | priority | 4 | 60, 58, 60 | 3.97 | 11.20 | 17.67 | 32.83 |
| 1250 | priority | 5 | 64, 60, 62 | 2.33 | 9.19 | 17.62 | 29.14 |
| 1250 | priority | 6 | 64, 62, 62 | 0.61 | 8.71 | 17.68 | 27.00 |
| 1250 | priority | 7 | 65, 63, 62 | 0.09 | 8.47 | 17.75 | 26.31 |
| 1250 | fifo | 7 | 51, 47, 48 | 0.19 | 45.47 | 17.64 | 63.30 |
| 1250 | rr | 7 | 54, 53, 54 | 0.27 | 29.45 | 17.74 | 47.46 |
