# R · DMA latency with six CPUs and one camera

**Choose priority with seven slots for the 1,250 µs time base.**
It was the first priority depth to clear the two-cycle margin on all
three seeds. Six slots met the original 40-cycle deadline on only
178 of 188 bursts (94.7%). Seven slots reached 186 of 190 (97.9%),
with a pooled p95 of 36.79 cycles and a worst-seed p95 of 37.55.
At the same depth FIFO p95 ranged from 106.16 to 126.61 and round
robin from 84.36 to 104.00. Both missed the target on all seeds.

![DMA p95 and mean latency components by priority queue depth](depth.png)

**Confidence is limited.** Seven slots passed by 2.45 cycles against
the deadline, just 0.45 beyond the chosen margin. Four bursts still
exceeded 40 cycles. Each seed contributed 62–65 bursts at this depth,
so the fourth slowest determined its p95. A few extra long waits could
change the decision. This is the observed minimum for the priority
sweep under this workload. The other policies were tested at the
selected depth only.

**At the default 100 µs clock all three tested depths failed.** At
seven slots, DMA p95 ranged from 84.06 to 103.57 cycles. Average DMA
service alone took 25.37 cycles, compared with 17.75 at the longer
scale and a nominal cost of 16. The seven-slot result depends on the
time base. This evidence cannot certify a hardware deadline.

## Decision rule and method

The requirement is that at least 95% of DMA bursts finish within 40
cycles of the first submission attempt. This includes any wait for a
queue slot, waiting for a grant and bus service. Both DMA reads and
writes count. The decision rule was set before the depth sweep. Require
the nearest-rank p95 to be **at most 38 cycles in each of seeds 0, 1 and
2**. This leaves 5% of the budget for variation and prevents a good seed
from masking a poor one. The two cycles are an engineering allowance.
The [tables](results.md) also give
the exact pooled p95 and fraction meeting the original deadline.

The workload uses the default 64-byte lines, 8-byte bus, six wait states
on both segments and one DMA engine with 60–140 idle cycles between
completion and the next request. Each run lasts 20 seconds with tracing
off. Seeds match across configurations. Wall-clock scheduling can change
the work completed in each run.

### Time base

The default 100 µs cycle gave DMA p95 values of 82.49, 79.72 and 84.62
cycles at depth 13 with priority. Each CPU can have at most one posted
victim and one fill outstanding. Even if all 12 CPU requests are queued
together, the single DMA can enter immediately at depth 13. Larger queues
cannot remove any further blocking. A granted transfer still holds the
bus until completion.

[The direct timing probe](../../codebase/test.log) showed large late
wake-ups on this host at 100 µs. For the depth sweep the experiment
increases wall time per model cycle to 1,250 µs. This makes the same
absolute scheduling delay 12.5 times smaller in cycle units. All model
costs and workload settings stay fixed. The default runs measured
190,000 cycles after 10,000 warm-up cycles. The longer cycle triggers
the simulator's half-run warm-up cap, leaving 8,000 measured cycles
after 8,000 warm-up cycles. This reduces the sample count and increases
the influence of a few late bursts.

### Search and controls

Priority gives the sole high-priority DMA the next grant after admission.
Sweep priority from one slot upward until all three seeds pass, checking
every smaller depth. At the selected depth run FIFO and round robin as
controls. FIFO can place older CPU requests ahead of DMA. Round robin
can serve other initiators before reaching DMA0. With only one waiting
slot the arbiter has no choice. A full queue can block a burst before
any of the policies can select it.

## Latency bound and area assumptions

If DMA enters immediately and there is no scheduling overhead, at most
the remaining part of one non-preemptible transfer precedes its own.
Nominal service takes 1 + 1 + 6 + 64/8 = 16 cycles. The resulting
32-cycle upper bound applies to priority after admission. A smaller
queue can add a wait for space and blocked submitters compete to enter.
The simulator also has variable wake-up delays. Neither effect has a
fixed deadline in this implementation.

The nominal bound is sensitive to bus width. With six waits, a 4-byte
bus gives a bound of 48 cycles, while a 16-byte bus gives 24. At 8 bytes
per beat, each extra wait state on both segments adds two cycles to the
bound. These are calculations for the immediate-admission case.

The area estimate uses the age-ordered queue and gate assumptions in
[A2](../a2/README.md). Seven initiators fit in three ID bits. A priority
entry uses 16 address bits, three ID bits and one bit each for read/write,
class and validity, or 22 flip-flops (FF). Grant selection for Q slots
uses Q high-class masks, Q gates to detect an empty mask, 2Q gates for
fallback and 2Q gate equivalents (GE) for first-set selection. At 6–8 GE
per FF, adding one slot costs approximately **138–182 GE**, including
the extra selector logic. Data buffers, common insertion and compaction
logic, and the bus state machine are outside this estimate.

| Policy | Slots | Storage including pointer (FF) | Selection (GE) | Estimated total (GE) |
| --- | ---: | ---: | ---: | ---: |
| Priority | 6 | 132 | 36 | 828–1,092 |
| Priority | 7 | 154 | 42 | 966–1,274 |
| FIFO | 7 | 147 | 14 | 896–1,190 |
| Round robin | 7 | 154 | 685 | 1,609–1,917 |
| Priority | 13 | 286 | 78 | 1,794–2,366 |

The seventh slot buys a 3.2 percentage point improvement in observed
on-time share for 138–182 GE. At seven slots, priority costs 70–84 GE
more than FIFO for the class bits and selection logic. Round robin uses
21 bits per slot and a seven-bit one-hot pointer. Following the A2
design, the selector costs about 490 GE for qualified ID matches,
42 for pending-owner reductions, 6 for the prefix mask, 42 for owner
selection, 91 for matching slots and 14 for oldest-slot selection.
Thirteen priority slots would cost another 828–1,092 GE over seven
to guarantee space on arrival even if all 12 CPU requests were queued.

## Reproduce and verify

From the project root, use Python 3 to check the saved [counter
data](raw.csv) and [burst samples](samples.csv) and rebuild the tables.

```sh
python3 experiments/r/analyse.py
python3 -B experiments/r/plot.py
```

The checker uses the Python standard library. The optional figure
requires Matplotlib. Both scripts accept a results directory argument.

For a fresh run use Bash or POSIX sh with GCC 13 and GNU ld on Linux.
The collection prints the path of a new temporary directory and takes
one minute per three-seed point. Pass that directory to the second
command to analyse the new data.

```sh
sh experiments/r/collect.sh
python3 experiments/r/analyse.py /path/printed/by/collect
```

The scaled build links [a small wrapper](samples.c) around
`metrics_summarize`. After all threads join, the simulator sorts the
DMA samples and the wrapper exports the exact nanosecond durations.
The checker divides by nanoseconds per cycle, recalculates the mean,
nearest-rank p95 and maximum, and compares them with each CSV summary.
It checks the configuration, timing window, queue depth, integrity,
DMA counts and progress for every CPU. The baseline used the regular
binary and provides per-seed summary statistics.
