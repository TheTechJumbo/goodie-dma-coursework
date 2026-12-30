# ELE430 assessment grid review

Compared [the grid](docs/2.%20Assessment%20Grid.pdf) with codebase/, the [numbered submission](submissions/220140478/) and the saved experiment results. The numbered ZIP matches the working source, tests and logs. This is an evidence review, not an awarded grade.

## Code, tests and run · 50 marks

| Ref | Marks | Evidence and remaining risk |
|---|---:|---|
| C1 | 6 | Clean extracted build passed with GCC 13.3 and no warnings. Makefile has all, test and clean. README documents examples. Include the separate analytics command in the final clean-build recipe for one-command reproduction. |
| C2 | 6 | params.h centralises model settings. queue.c and cpu.c have independent tests. bus.h documents the single lock and memory ownership. Clarify which metrics fields the bus alone updates and when main can read them. |
| C3 | 4 | CLI tests passed. main.c checks thread creation and joins, bus.c unwinds partial initialisation. Fatal pthread errors in bus.c:24 and main.c:19 exit directly. Complete cleanup on every failure path is unproven. |
| C4 | 10 | bus.c:132–157 broadcasts under the mutex. Predicate loops cover admission, completion and idle waits. main.c joins workers. One-slot watchdog passed. test.log §§5–6 records clean ThreadSanitizer runs. Explain why an already granted transfer must complete during shutdown. |
| C5 | 6 | Passing tests cover all policies, queue limits, segment boundaries, corruption, cache hits and dirty eviction, posted write-back ordering and shutdown. |
| C6 | 6 | tests/analytics.py passed across three seeds. Checks include AMAT, queue residence, utilisation, trace accounting and grant order. test.log §7 records two deliberately altered counters caught by the checker. |
| C7 | 6 | output.c provides configuration, status and summaries with CSV support. The simulator and saved logs identify candidate 220140478. Saved log headers were corrected after collection. |
| C8 | 3 | Optional trace links attempts, admission, grant and completion by initiator, attempt and sequence. The saved priority extract demonstrates ordering. Include competing requests to demonstrate why priority wins. |
| C9 | 3 | All three policies tested. Full simulator builds with widths 4 and 16 each ran with zero integrity failures. Seeded streams do not guarantee identical wall-clock scheduling. |

## Report and analysis · 50 marks

| Ref | Marks | Evidence and remaining risk |
|---|---:|---|
| R1 | 5 | Sections and numbered figures are present. Table 1 points to codebase/test.log, which is test.log at ZIP root. Add exact experiment settings for reproduction. |
| R2 | 10 | Page 1 describes processes, channels and owed cycles. Add the reason for predicate rechecks, single-lock deadlock argument, stop broadcasts, joins and destruction. Explain why condition variables fit these predicates. |
| R3 | 3 | The report contrasts workloads but misses direct trace evidence. In logs/run-priority.log CPU0 attempt 17 waits 127.920 cycles for admission. Its write-back completes at 3534.563 before fill 18 is granted at 3642.547. This shows blocking and ordering, not priority overtaking. |
| R4 | 7 | Page 2 covers tests, overshoot, queue law and negative controls. Give one numerical measured versus nominal utilisation comparison alongside the queue-law error. |
| R5 | 15 | A1–A3 include ranges, saturation, latency and ageing. Add maximum latency and quantify how much queueing contributes to the AMAT gap using matched runs. Explain why priority cannot reorder a single queued request. |
| R6 | 10 | experiments/r/results.md confirms seven priority slots at 1,250 µs/cycle give seed p95 values 36.16, 37.55 and 34.77 cycles versus 52.11, 41.19 and 34.97 at six slots. At 100 µs all seven-slot seeds fail. Keep the qualification prominent. Include the scaled build flag -DCYCLE_MICROSECONDS=1250 and explain entry bits and arbiter cost. experiments/r/samples.c used for pooled results is outside the ZIP. |

## Required checks

- G1. Page 5 includes Acknowledge, Describe and Evidence. Keep it current if incorporating further AI-assisted changes.
- G2. JPlag remains a marker check.
- G3. Local GCC 13.3 clean build, make test and python3 tests/analytics.py passed. The exact lab image and a fresh ThreadSanitizer run were not verified in this review.
- G4. Split transactions are optional. Point explicitly to timing sensitivity for R5 and blocked-waiter and fault tests for C4. Counter alterations alone test analytics, not thread safety.
