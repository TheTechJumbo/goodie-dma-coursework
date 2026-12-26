# A1 and A3 CPU-count sweep

The sweep ran on Linux Mint 22.3 with GCC 13.3.0. Each CPU count from 1 to 8
used seeds 0, 1 and 2 with one DMA engine, priority arbitration and an
eight-slot queue. Runs were sequential, with tracing off. Each run lasted
10 seconds, including a 10,000-cycle (1 s) warm-up and 90,000 measured
cycles. The default cycle was 100 µs, the bus width was 8 bytes and both
segments used 6 wait states.

- [raw.csv](raw.csv) contains the simulator's CSV rows for all 24 runs.
- [summary.csv](summary.csv) gives the mean, minimum and maximum across
  seeds for each CPU count. AMAT differences are paired within each run.
- [sweep.pdf](sweep.pdf) and [sweep.png](sweep.png) show the same four panels.
  Markers show the mean and whiskers span the observed minimum and maximum.

## Reproduce

Run from the project root in Bash with GCC 13 and Python 3 with Matplotlib
installed. The collection takes about four minutes. The temporary directory
keeps the new measurements separate from the saved sweep.

```bash
(
  set -eu
  sweep_dir=$(mktemp -d)
  cp -r codebase "$sweep_dir/build"
  cp experiments/a1-a3/analyse.py "$sweep_dir/"
  make -s -C "$sweep_dir/build" clean
  make -s -C "$sweep_dir/build" -j4 CC=gcc-13 CFLAGS='-std=c11 -O2 -Werror -pedantic'
  mkdir "$sweep_dir/runs"
  for seed in 0 1 2; do
    for n in 1 8 2 7 3 6 4 5; do
      timeout 15 "$sweep_dir/build/dma-sim" -C -n "$n" -D 1 -q 8 -p priority -S "$seed" -t 10 \
        > "$sweep_dir/runs/n${n}-s${seed}.csv"
    done
  done
  awk 'FNR > 1 || NR == 1' "$sweep_dir"/runs/*.csv > "$sweep_dir/raw.csv"
  python3 "$sweep_dir/analyse.py"
  printf 'Sweep written to %s\n' "$sweep_dir"
)
```

To rebuild the plots and summary from the saved data, run
`python3 experiments/a1-a3/analyse.py`. The script checks the run matrix,
timing configuration, measurement windows, integrity counters and
transfer counts. It independently recalculates throughput, bandwidth
and both AMAT values from the underlying counters.

## Reading the plots

A1 uses all completed transfers, including posted write-backs and DMA
traffic. Every transfer carries 64 bytes across the cut from initiators
to memory. The bus carries up to 8 bytes in a data cycle. A default
transaction uses eight data cycles and eight arbitration, address and
wait cycles, so the nominal sustained limit is 64 / 16 = 4 bytes per
cycle even when the bus is continuously occupied. Actual busy time
includes late wake-ups, as measured in section 7 of
[the test log](../../codebase/test.log), which lowers bandwidth further.

A3 pools CPU accesses within each run. With miss fraction *m* and dirty
victims per miss *d*, the nominal formula is 1 + *m*(17 + 16*d*). The
measured value uses the observed fill latency, including admission and
queue waits and competing bus service. A posted victim consumes service
ahead of its fill. The formula includes that nominal cost. The gap can
also include late wake-ups and dispatch overhead, which the one-CPU,
no-DMA check in the test log measured separately.

## Observations from this sweep

- **Saturation.** All three runs at seven and eight CPUs exceeded 99%
  busy time. The highest mean throughput was 42.98 transfers per 1,000
  cycles at six CPUs (40.96–45.10 across seeds). The ranges at six, seven
  and eight overlap.
- **Bandwidth.** At eight CPUs, the bus was 99.51% busy on average and
  carried 2.60 bytes per cycle (2.48–2.68 across seeds). These wall-clock
  runs include the host's sleep overshoot, so the plateau is specific to
  this environment and time base.
- **AMAT.** The mean measured value rose from 2.94 cycles at one CPU to
  9.99 at eight CPUs. Formula AMAT stayed around 2 cycles. The paired gap
  at eight CPUs was 8.01 cycles on average (7.50–8.83 across seeds).
  Even the one-CPU runs here include competing DMA traffic.
- **Verification.** All 24 runs exited successfully and recorded zero
  integrity failures. Replacing a saved bandwidth value with the
  theoretical peak in a temporary copy triggered the bandwidth check.
