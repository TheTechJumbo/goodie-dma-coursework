#ifndef METRICS_H
#define METRICS_H

#include "queue.h"

#define CYCLE_NS (1000ULL * CYCLE_MICROSECONDS)

/* Absolute CLOCK_MONOTONIC timestamps. Immutable once workers are started. */
struct measurement_window {
    uint64_t origin_ns, start_ns, deadline_ns;
};

/* Lifetime counts include warm-up, queued work left at stop and final drain. */
struct request_counts {
    uint64_t tried, admitted, granted, completed;
};

struct traffic {
    struct request_counts lifetime;
    uint64_t completed, fills, write_backs, reads, writes;
    uint64_t queueing_ns, max_queueing_ns, residence_ns;
    uint64_t busy_ns, nominal_cycles;
};

struct latencies {
    uint64_t *values_ns;
    size_t count, capacity;
    uint64_t sum_ns;
};

/* Bus mutex protects updates. Each CPU keeps its own access counters. */
struct metrics {
    struct measurement_window window;
    struct traffic initiator[DMA_COUNT_MAX + CPU_COUNT_MAX];
    struct latencies cpu, dma;
    uint64_t segment_busy_ns[MEMORY_SEGMENT_COUNT];
    uint64_t end_ns, last_change_ns, queue_area_ns;
    size_t depth, max_depth;
};

struct cpu_metrics {
    uint64_t accesses, misses, dirty_victims;
    uint64_t fill_latency_ns, nominal_cycles;
};

/* All durations in summaries are cycles. Utilisations and rates are fractions,
 * except where units are stated. A zero sample count gives zero statistics. */
struct latency_summary {
    size_t samples;
    double mean, p95, maximum;
};

struct traffic_summary {
    struct request_counts lifetime;
    uint64_t completed, fills, write_backs, reads, writes;
    double per_1000_cycles, utilisation, mean_nominal_service;
    double mean_queueing, max_queueing, mean_residence;
};

struct cpu_summary {
    uint64_t accesses, misses, dirty_victims;
    double miss_rate, dirty_fraction, measured_amat, formula_amat;
};

struct summary {
    double warmup_cycles, cycles;
    struct traffic_summary initiator[DMA_COUNT_MAX + CPU_COUNT_MAX], total;
    double segment_utilisation[MEMORY_SEGMENT_COUNT], data_utilisation;
    double bytes_per_cycle, peak_bytes_per_cycle;
    double mean_depth;
    size_t max_depth;
    struct latency_summary cpu_latency, dma_latency;
    struct cpu_summary cpu[CPU_COUNT_MAX], overall;
};

uint64_t monotonic_ns(void);
void metrics_init(struct metrics *m, uint64_t origin_ns, unsigned seconds);
void metrics_destroy(struct metrics *m);

/* Record transitions in bus order. tried_ns is captured before locking. */
void metrics_try(struct metrics *m, struct request *request, uint64_t tried_ns);
void metrics_admit(struct metrics *m, struct request *request, uint64_t now_ns);
void metrics_grant(struct metrics *m, struct request *request, uint64_t now_ns);
/* False on allocation failure. Stop the run and discard incomplete results. */
bool metrics_complete(struct metrics *m, struct request *request, uint64_t now_ns);
void metrics_stop(struct metrics *m, uint64_t now_ns);

/* For a hit pass NULL for both requests. For a clean miss pass only the fill. */
void metrics_access(struct cpu_metrics *cpu, const struct measurement_window *window,
                    uint64_t finished_ns, const struct request *fill,
                    const struct request *victim);

/* After all joins, before destroy. Sorts the latency samples in place. */
void metrics_summarize(struct metrics *m, const struct cpu_metrics cpus[],
                       int cpu_count, struct summary *summary);

#endif
