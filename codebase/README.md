# CPU, bus and DMA simulator

Run `make`, then `./dma-sim -n 1 -D 0 -t 1 -S 0` for a single CPU or
`./dma-sim -n 8 -D 2 -q 2 -p rr -t 1 -S 0` for all ten initiators.
Use `-h` for options or `-c` to validate a configuration without running it.
`make test` runs the CLI, queue, memory, private cache and threaded channel
tests on Linux. The threaded tests pause bus service to check grant order
and fill completion under all three policies. They also wait for threads to
block on an empty queue, a full queue, completion and timed delays before
triggering shutdown. A final one-second run with `-n 8 -D 2 -q 1` has a
five-second watchdog so a hang fails the test.

## Cache and workload

Each CPU has a private 4 KiB direct-mapped cache of 64-byte lines. A store
allocates on a miss, rewrites the line and marks it dirty. On a dirty
eviction, the CPU submits the victim and then the fill, waiting only for
the fill. All policies grant the older request first. Since the bus handles
one transfer at a time, the victim buffer is free by fill completion.
Caches are non-coherent, so reads can see stale but intact lines.

Each CPU or DMA thread has its own SplitMix64 state derived from `-S`.
CPU streams use fixed indices so changing the DMA count keeps the CPU
workloads the same. A CPU normally accesses its own 2 KiB region, with
3% of accesses drawn from all memory. See `params.h` for workload values.

## Timing and ownership

One model cycle is 100 µs on `CLOCK_MONOTONIC` (see `params.h`). This clock
is independent of changes to calendar time. Each CPU batches compute,
lookup and post-fill delivery cycles. It sleeps for the accumulated cycles
before submitting a miss or when the total passes 200 cycles. Time blocked
on the queue or fill already passes on the clock. Each DMA waits once per
60–140 cycle idle interval. The bus sleeps once per transaction, requesting
1.6 ms for 16 cycles at the defaults. Batching reduces scheduler overshoot,
though wake-ups can still be late and completion counts can vary by run.

One mutex protects queue admission, grants, completion and stop broadcasts.
Condition waits release it atomically. The bus alone accesses memory during
a run and holds no lock while servicing a grant. Each initiator checks its
own request state after a wake-up. CPUs also check the atomic stop flag
between accesses. At timeout, main sets the stop flag and wakes all waiters
while still holding the mutex. Queued work is abandoned and a granted
transfer finishes. Main keeps request storage alive until all threads join,
then destroys the condition variables and mutex.

## Measurement window

The timeout starts just before thread creation. The first 10,000 cycles
give empty caches time to fill. This follows the suggested warm-up in
§2.8 and allows about 625 nominal bus transfers, compared with 256 lines
in the eight CPUs' local regions combined. Contention and late wake-ups
can reduce that count. Warm-up is capped at half the timeout so a one-second
smoke test still measures 5,000 cycles at the default clock. Use runs of
at least 20 seconds for tail latency. To include cold starts, rebuild
with `make clean && make CPPFLAGS=-DWARMUP_CYCLES=0`.

Throughput, bandwidth and request distributions use transactions completed
from the end of warm-up up to, but excluding, the timeout. A request
crossing the start contributes its entire wait and latency. A transfer
finishing after timeout counts only in the lifetime totals, though its
time holding the bus before timeout still counts towards utilisation.
After joining, main checks each initiator's lifetime admissions against
grants plus queued requests, and grants against completions. Integrity
failures count throughout the run.

| Quantity | Start | End |
| --- | --- | --- |
| Latency | Submission attempt, before locking | Completion on the bus |
| Queueing time | Same attempt | Grant |
| Time in queue for Little's law | Admission after waiting for space | Grant |
| Bus busy time | Grant | Completion on the bus |

At every admission, grant and stop, the simulator adds the old depth times
the elapsed interval to the queue area. It clips these intervals and busy
time to the measurement window. This preserves partial intervals at both
edges. Small differences from a calculation using only completed transfers
are expected. Busy time includes scheduler delays. Nominal service uses
the configured wait states for each address. Data utilisation counts the
nominal beats of completed transfers per measured cycle, and bandwidth
counts their bytes per cycle.

CPU latency includes fills only. Both DMA reads and writes enter DMA
latency. The p95 is the sample at rank `ceil(0.95 × count)` after sorting,
starting at rank one. Posted write-backs count in both waits, throughput,
bandwidth and utilisation. A hit is timed at wall time plus owed cycles.
A miss is counted at fill completion. Its measured cost is the lookup,
the fill latency and one delivery cycle. This excludes time blocked
submitting the victim, as specified in Appendix C.6. Formula AMAT replaces
the latency with nominal fill and any victim service costs. With equal
segment timings this gives `1 + m × (1 + fill + d × fill)`. Overall means
use pooled counts and durations.

## Output

The default output shows the effective and compiled configuration, local
date and time, host name and candidate number at startup. The candidate
number is set in `params.h`. Progress lines report elapsed cycles, current
queue depth and lifetime completions roughly once a second. The final
summary reports rates and durations over the measurement window.

Use `./dma-sim -C -t 2 -S 0 > results.csv` for CSV. Each row contains
the configuration, a scope such as `Overall` or `CPU0`, a metric name
and its value. Startup and progress messages go to stderr in CSV mode.

Add `-v` to trace transactions on stderr. The initiator and attempt
number identify each request before admission. The sequence number is
assigned on admission and follows the request through grant and completion.
At shutdown the trace labels abandoned queued requests and rejected
submissions. Trace output adds overhead to measured times.

After all joins and before
`bus_destroy`, `metrics_summarize` provides the full results in
`struct summary` (see `metrics.h`). Durations are in cycles and
utilisations are fractions. Empty populations have zero counts and zero
statistics. `make test` checks the arithmetic with synthetic timestamps
and the request transitions with real threads.
