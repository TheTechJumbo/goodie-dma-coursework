#ifndef PARAMS_H
#define PARAMS_H

/* Replace with the nine-digit candidate number before submission. */
#define CANDIDATE_NUMBER "000000000"

/* Run-time option bounds and defaults from Section 2.10. */
#define CPU_COUNT_MIN 1
#define CPU_COUNT_MAX 8
#define CPU_COUNT_DEFAULT 4
#define DMA_COUNT_MIN 0
#define DMA_COUNT_MAX 2
#define DMA_COUNT_DEFAULT 1
#define QUEUE_DEPTH_MIN 1
#define QUEUE_DEPTH_MAX 32
#define QUEUE_DEPTH_DEFAULT 8
#define TIMEOUT_SECONDS_MIN 1
#define TIMEOUT_SECONDS_MAX 600
#define TIMEOUT_SECONDS_DEFAULT 10
#define ARBITRATION_POLICY_DEFAULT ARBITRATION_PRIORITY

/* Scaled monotonic wall clock, host microseconds per model cycle. */
#ifndef CYCLE_MICROSECONDS
#define CYCLE_MICROSECONDS 100
#endif
#if CYCLE_MICROSECONDS <= 0
#error "CYCLE_MICROSECONDS must be positive"
#endif

/* Discard at most half a short run. Set to zero to measure cold starts. */
#ifndef WARMUP_CYCLES
#define WARMUP_CYCLES 10000
#endif
#if WARMUP_CYCLES < 0
#error "WARMUP_CYCLES must be nonnegative"
#endif

/* Memory and cache geometry in bytes. The segments are contiguous. */
#define MEMORY_SEGMENT_COUNT 2
#define MEMORY_SEGMENT_BYTES (32 * 1024)
#define MEMORY_BYTES (MEMORY_SEGMENT_COUNT * MEMORY_SEGMENT_BYTES)
#define CACHE_BYTES (4 * 1024)
#define LINE_BYTES 64
#define WORD_BYTES 4
#define CACHE_LINE_COUNT (CACHE_BYTES / LINE_BYTES)

/* Set bus width to 4, 8 or 16 bytes per beat. Wait states are per segment. */
#ifndef BUS_WIDTH_BYTES
#define BUS_WIDTH_BYTES 8
#endif
#ifndef SEGMENT_0_WAIT_STATES
#define SEGMENT_0_WAIT_STATES 6
#endif
#ifndef SEGMENT_1_WAIT_STATES
#define SEGMENT_1_WAIT_STATES 6
#endif

#if BUS_WIDTH_BYTES != 4 && BUS_WIDTH_BYTES != 8 && BUS_WIDTH_BYTES != 16
#error "BUS_WIDTH_BYTES must be 4, 8 or 16"
#endif
#if SEGMENT_0_WAIT_STATES < 0 || SEGMENT_1_WAIT_STATES < 0
#error "Segment wait states must be nonnegative"
#endif

/* Model costs in bus cycles. Data beats and wait states are additional. */
#define BUS_ARBITRATION_CYCLES 1
#define BUS_ADDRESS_CYCLES 1
#define BUS_DATA_BEATS ((LINE_BYTES + BUS_WIDTH_BYTES - 1) / BUS_WIDTH_BYTES)
#define CACHE_LOOKUP_CYCLES 1
#define FILL_DELIVERY_CYCLES 1
#define CPU_OWED_LIMIT 200 /* Repay even on long runs of private hits. */

/* Workload probabilities are percentages. CPU regions alternate segments. */
#define CPU_COMPUTE_CYCLES_MIN 1
#define CPU_COMPUTE_CYCLES_MAX 5
#define CPU_STORE_PERCENT 20
#define CPU_LOCAL_ACCESS_PERCENT 97
#define CPU_LOCAL_REGION_BYTES (2 * 1024)
#define CPU_LOCAL_REGION_STRIDE_BYTES (4 * 1024)
#define DMA_IDLE_CYCLES_MIN 60
#define DMA_IDLE_CYCLES_MAX 140
#define DMA_WRITE_PERCENT 50

#endif
