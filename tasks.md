# ELE430 coursework tasks

Use the exact Codex model IDs and reasoning settings listed below. Start with the queue and arbiter, then build and validate the simulator before collecting experimental results. The [coursework brief](docs/1.%20Coursework%20Assignment.pdf) defines the requirements. Check Blackboard for definitive submission details.

| Done | Task | Model | Reasoning |
| --- | --- | --- | --- |
| [x] | Set up the C project, parameter header, CLI validation, and Makefile targets `all`, `test`, and `clean`. Build with `-Wall -Wextra`. | `gpt-6.2-sol` | `medium` |
| [x] | Implement the bounded request queue and FIFO, priority, and round-robin arbitration. Unit-test full and empty states, tie-breaking, and write-back-before-fill ordering. | `gpt-6.3-astra` | `high` |
| [x] | Implement two memory segments, address decoding, bus service timing, and line integrity checks. Test segment boundaries and detection of torn and mis-addressed lines. | `gpt-6.3-astra` | `high` |
| [x] | Choose and justify a time base. Implement the bus and one DMA thread, with blocking queue admission, completion signals, and per-thread random state. | `gpt-6.3-astra` | `high` |
| [x] | Add one CPU and its private cache. Test hits, misses, dirty eviction, posted write-backs, and fill completion. Add support for up to eight CPUs and two DMA engines. | `gpt-6.3-astra` | `high` |
| [x] | Implement timeout and cleanup. Verify that all waiters wake, all threads join, and the simulator exits under full-queue pressure (`-n 8 -D 2 -q 1`). | `gpt-6.3-astra` | `high` |
| [x] | Add warm-up handling and performance counters. Track queue admission, grant, and completion separately so latency, queueing time, and time spent in the queue use the correct boundaries. | `gpt-6.3-astra` | `high` |
| [x] | Add startup configuration, periodic status, the final summary, CSV output, and an opt-in request trace. Return a nonzero exit status on errors or integrity failures. | `gpt-6.2-sol` | `medium` |
| [ ] | Run unit and integration tests, including heavy contention (`-n 8 -D 2 -q 2`) and ThreadSanitizer. Save the test log. | `gpt-6.3-astra` | `high` |
| [ ] | Validate no-contention AMAT, timing error or repeatability, Little’s law, and the utilisation law. Escalate to `xhigh` if an intermittent race, hang, or unexplained measurement discrepancy blocks validation. | `gpt-6.3-astra` | `high`, escalate to `xhigh` if blocked |
| [ ] | Run the A1 CPU-count sweep with at least three seeds per point and plot throughput, utilisation, and bandwidth. Reuse the runs for A3 to compare measured and formula AMAT under load. | `gpt-6.2-sol` | `medium` |
| [ ] | Run A2 at saturation. Compare FIFO and priority across seeds, including latency tails and queueing by initiator. Estimate gate and flip-flop costs for all three arbiters. | `gpt-6.3-astra` | `high` |
| [ ] | Run R with six CPUs and one DMA engine. Use multiple seeds to assess the 40-cycle DMA p95 target, gather evidence for the candidate queue depth and the depth below it where valid, and estimate area cost. | `gpt-6.3-astra` | `high` |
| [ ] | Write the report using your own analysis and recommendation. Include the architecture diagram, validation evidence, plots, run-log commentary, and AI-use declaration. Use AI for wording support if helpful. | `gpt-6-luna` | `medium` |
| [ ] | Prepare the README, two run logs with different options, a short debug-trace extract, and the test log. Verify the ZIP builds and runs from an empty directory on the Mint 22 lab image with GCC 13. Check candidate-number naming and package the two submissions. | `gpt-6-luna` | `medium` |
