# A2 arbitration at saturation

The [A1 sweep](../a1-a3/summary.csv) measured 99.40–99.63% bus utilisation
at eight CPUs with one DMA engine and an eight-slot queue. A2 uses this
configuration with FIFO and DMA priority. The [comparison tables](results.md)
show the four-seed ranges and matched results. The [raw data](raw.csv)
contain the simulator's full per-run counters.

## What changed with priority

All eight runs kept the bus 99.52–99.64% busy. In every matched pair,
DMA p95 fell and CPU fill p95 rose. The mean of the four DMA p95 values
fell from 329.05 to 113.32 cycles (65.6%). CPU p95 rose from 340.41 to
374.51 cycles (10.0%). Mean completions per run changed from 640.5 to
1,197.75 DMA bursts and from 5,006 to 4,703.25 CPU fills.

The queue held about 6.4 entries on average under each policy. With
several requests to choose from, priority cut DMA time from admission
to grant from 152.12 to 16.38 cycles. Time from attempt to admission
averaged 8.30 cycles under FIFO and 7.23 under priority, obtained by
subtracting mean residence from mean queueing. Most of the DMA saving
therefore came after admission.

**CPU progress and ageing.** There was no observed CPU-class starvation.
Every CPU completed at least 557 fills in every run, even though the
longest individual CPU queueing times reached 2,250.31 cycles under
FIFO and 1,605.59 under priority, both on CPU1. The two policies serve
CPUs in admission order. The single DMA waits for completion and then
idles for 60–140 cycles, giving queued CPUs opportunities for service.
The finite samples give no worst-case wait guarantee. The maxima vary
considerably between runs, and a request still waiting at the end is
absent from these statistics.

With sustained high-priority traffic, a hardware ageing rule could
promote the oldest waiting CPU request after a threshold of bypassing
grants. Break ties by original admission order so the write-back still
precedes the fill. This protects admitted requests. Fair admission to
a full queue would also need an ordering rule for blocked submitters.

## Method

Each run lasted 20 seconds at 100 µs per cycle, with tracing off. The
first 10,000 cycles warmed up the system. Each of the remaining 190,000
cycles contributed to utilisation. Latency and queueing statistics cover
requests completed during this window, including their full waits.
The CPU latency population comprises fills. The DMA population includes
reads and writes. The simulator takes the sample at rank ⌈0.95 × count⌉
in ascending order for p95.

Latency starts at the submission attempt and ends at completion.
Queueing has the same start and ends at grant, so it includes time
blocked outside a full queue. Queueing statistics include posted
write-backs. The priority rule acts on admitted requests. It cannot
pre-empt the transaction in service or reserve a slot for a blocked DMA.
At depth one the sole admitted request would win under either policy.

The two policies ran sequentially for each seed, alternating which went
first. Matching seeds fixes the random streams. Scheduling and the
number of draws consumed can vary. In particular, the DMA starts its
next idle interval after its previous request completes. Faster service
lets it issue more bursts in the same time. Wall-clock wake-up delays
also contribute to the observed tails, as discussed in [the timing
checks](../../codebase/test.log).

## Hardware estimates

The following is one possible hardware implementation for nine initiators
and eight queue slots. It uses an age-ordered queue so a first-set circuit
can choose the oldest matching entry. The simulator represents the same
order with software sequence numbers. Each design preserves a CPU's
write-back before its fill. Costs cover selection logic and queue storage.
The data path, common queue insertion and compaction logic, and bus state
machine are outside the estimate.

Using Appendix A, a four-bit equality test costs about 12 gate equivalents
(GE), first-set selection across *k* inputs costs 2*k* GE and a flip-flop
(FF) costs 6–8 GE. For a rough count, allow 1 GE for a simple two-input
gate or inverter. A queue entry holds 16 address bits, 4 owner bits, one
read/write bit and one valid bit. A dedicated priority design stores one
extra class bit per entry. Write data stays at the initiator.

| Design | Queue FF | Selector FF | Selection logic (GE) | Storage plus selection (GE) |
| --- | ---: | ---: | ---: | ---: |
| FIFO | 176 | 0 | 16 | 1,072–1,424 |
| Priority | 184 | 0 | 48 | 1,152–1,520 |
| Round robin | 176 | 9 | 1,213 | 2,323–2,693 |

- **FIFO** selects the first valid slot in age order using about 2 × 8 GE.
- **Priority** ANDs the eight valid bits with their class bits (8 GE).
  An OR reduction and inversion detect an empty high-priority set (8 GE).
  Eight ANDs and eight ORs enable all valid entries in that case (16 GE).
  First-set chooses the oldest eligible entry (16 GE). The extra cost
  over FIFO is about 80–96 GE, including the eight stored class bits.
- **Round robin** stores the next owner in a nine-bit one-hot register.
  A grant rotates the winning one-hot vector by one position through
  wiring. An initial DMA0 bit starts the search. For each slot and owner,
  compare the four-bit ID and qualify by validity (8 × 9 × 13 = 936 GE).
  Nine OR reductions form the pending-owner vector (9 × 7 = 63 GE).
  A prefix OR of the pointer gives the eligible suffix (8 GE).
  Select the first pending owner in that suffix, wrapping to all pending
  owners if empty (9 ANDs, 8 ORs, one inversion, 9 ANDs, 9 ORs and
  18 GE for first-set, totalling 54 GE). Match the winning one-hot owner
  against each slot's qualified matches (8 × (9 + 8) = 136 GE), then
  first-set selects its oldest slot (16 GE).

These are order-of-magnitude estimates for separate fixed policies.
A runtime-selectable unit can share the queue and some selection logic.
The priority implementation could also derive class from the owner ID
to trade flip-flops for decoding logic.

## Reproduce

From the project root, run `python3 experiments/a2/analyse.py` to check
the saved CSV and regenerate the tables using the Python standard library.
The checks require at least 95% busy time in every run, consistent traffic
and queueing totals, the expected timing and seed matrix, and zero
integrity failures. To repeat the measurements in a fresh directory,
use Bash and GCC 13 as follows.

```bash
(
  set -eu
  dir=$(mktemp -d)
  cp -r codebase "$dir/build"
  cp experiments/a2/analyse.py "$dir/"
  cd "$dir"
  make -s -C build clean
  make -s -C build -j4 CC=gcc-13 CFLAGS='-std=c11 -O2 -Werror -pedantic'
  mkdir runs
  for seed in 0 1 2 3; do
    policies='fifo priority'
    if [ $((seed % 2)) -eq 1 ]; then policies='priority fifo'; fi
    for policy in $policies; do
      timeout 30 ./build/dma-sim -C -n 8 -D 1 -q 8 -p "$policy" -S "$seed" -t 20 \
        > "runs/$seed-$policy.csv"
    done
  done
  awk 'NR == 1 || FNR > 1' runs/*.csv > raw.csv
  python3 analyse.py
  printf 'A2 results saved in %s\n' "$dir"
)
```
