# ELE430 simulator study workbook

For each exercise, predict the answer on paper, check the linked evidence, then explain any difference aloud. Use assignment Appendix A to find the relevant lecture material and Appendix C to check the intended request flow. Keep your own notes on what you verified.

## 1. Draw the system

Read the [assignment brief](docs/1.%20Coursework%20Assignment.pdf) and [simulator README](codebase/README.md). Draw the CPU threads and private caches, DMA threads, bounded queue, bus thread and two memory segments. Mark where an initiator may block and who owns memory during a transfer. Add one CPU cache hit and one DMA write to your drawing. Which parts of the diagram does each touch?

Check your drawing against [main.c](codebase/main.c), [dma.c](codebase/dma.c) and [bus.c](codebase/bus.c). Explain how the bus can be busy while an initiator adds a request to the queue.

## 2. Trace a dirty miss

In [cpu.c](codebase/cpu.c), follow a cache hit, a clean miss and a dirty miss. For each one, write down the bus requests and the event the CPU waits for. Then use the eight-line CPU0 trace at the end of the [priority run log](codebase/logs/run-priority.log) to complete this table in cycles.

| Request | Attempt | Admission | Grant | Completion |
| --- | --- | --- | --- | --- |
| Write-back, attempt 17 | | | | |
| Fill, attempt 18 | | | | |

For each row subtract attempt from admission, admission from grant, and grant from completion. Add the three intervals to get latency. Which interval belongs in Little’s law when the queue depth counts only admitted requests?

<details>
<summary>Check the trace arithmetic</summary>

| Request | Before admission | In queue | In service | Total latency |
| --- | ---: | ---: | ---: | ---: |
| Write-back | 127.920 | 81.461 | 18.754 | 228.135 |
| Fill | 172.058 | 36.072 | 16.710 | 224.840 |

Use admission to grant for queue residence. The CPU attempts the fill while the write-back is outstanding. The bus handles one transfer at a time and each policy preserves order between the two requests from that CPU, so fill completion implies that the write-back has finished.

</details>

## 3. Explain arbitration and shutdown

- Assume all three requests are admitted in this order: CPU0 write-back, CPU0 fill, DMA0 read. For round robin, start the cursor at CPU0 and assume these are the only two initiators. Predict the full grant order under each policy, then check [queue.c](codebase/queue.c).
- Freeze a different run with a full queue and one granted request. Predict the outcome for a thread waiting for space, a thread waiting for a queued request, and a thread waiting for the granted request. Inspect the predicates in [bus.c](codebase/bus.c) and find the corresponding cases in [bus_test.c](codebase/tests/bus_test.c). Explain why condition waits release the mutex and why the predicates are checked again after wake-up.
- On the Mint lab image, run the README's build and test commands. Then compare a one-CPU run with the high-contention example. Use the supplied logs for the exercises if you are working away from the lab image.

<details>
<summary>Check the grant order and shutdown outcomes</summary>

FIFO grants write-back, fill, DMA read. Priority grants DMA read, write-back, fill. Round robin grants write-back, DMA read, fill. At timeout a blocked submitter can return without admission, a queued request can be abandoned, and a granted request finishes. The stop broadcast lets waiters recheck their predicates. The granted request still needs the completion signal.

</details>

## 4. Reconstruct the experiments

- **A1 and A3.** Use the eight-CPU row of the [sweep summary](experiments/a1-a3/summary.csv). Convert transactions per 1,000 cycles to bytes per cycle and compare with the reported bandwidth. Derive the nominal service time from arbitration, addressing, waits and data beats. Explain how busy fraction can approach 100% while bandwidth stays below the 8 bytes per cycle data-beat peak. Next derive the nominal AMAT formula from lookup cost, miss fraction and dirty victims per miss. Explain the difference between the measured and formula AMAT columns.
- **A2.** Use the [matched runs and queueing table](experiments/a2/results.md). Pick seed 0 and compute the percentage change in DMA p95 and CPU fill p95. Use the [experiment method](experiments/a2/README.md) to explain what priority can change before admission, after admission and during service. Explain what the smallest completion count per CPU shows and what a finite run leaves open.
- **R.** Use the [depth results](experiments/r/results.md). Apply both the 40-cycle target and the experiment's stricter per-seed 38-cycle rule to six and seven slots. Compare the seven-slot results at both time bases. Write your own recommendation and explain how sample size, scheduler delay and the cost of another queue entry affect your confidence.
- **Validation.** In [metrics.c](codebase/metrics.c) and [analytics.py](codebase/tests/analytics.py), find how mean queue depth and busy fraction are calculated. Explain why throughput × mean queue residence has units of requests, and why the measured busy fraction can exceed throughput × nominal service cycles. Identify which intervals cross the measurement-window boundaries.

## 5. Give a five-minute explanation

From a blank page, draw the system, narrate a dirty miss and the timeout behavior, explain one validation check, and defend the R recommendation. Then open the [report draft](report/ELE430-report-draft.pdf). For each major claim, point to the underlying source, test, log or data. Keep actual examples of how you checked or corrected AI-assisted work for the declaration.
