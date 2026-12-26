#include "../metrics.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do {                                              \
    if (!(condition)) {                                                    \
        fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE);                                                \
    }                                                                      \
} while (0)
#define NEAR(value, expected) CHECK(fabs((value) - (expected)) < 1e-9)

static void test_window(void)
{
    struct metrics m;
    metrics_init(&m, 123, 1);
    uint64_t warmup = WARMUP_CYCLES * CYCLE_NS;
    CHECK(m.window.start_ns == 123 + (warmup < 500000000 ? warmup : 500000000));
    CHECK(m.window.deadline_ns == 1000000123);
    metrics_stop(&m, 123);
    struct summary s;
    metrics_summarize(&m, NULL, 0, &s);
    CHECK(s.cycles == 0 && s.total.utilisation == 0 && s.mean_depth == 0);
    CHECK(s.dma_latency.samples == 0 && s.cpu_latency.p95 == 0);
    CHECK(s.overall.measured_amat == 0 && s.overall.formula_amat == 0);
    metrics_destroy(&m);
}

static void test_intervals(void)
{
    struct metrics m;
    metrics_init(&m, 0, 0);
    m.window.start_ns = 10 * CYCLE_NS;
    struct request dma = {.kind = REQUEST_DMA_READ};
    struct request wb = {.initiator = 1, .kind = REQUEST_WRITE_BACK,
                         .address = MEMORY_SEGMENT_BYTES};
    struct request fill = {.initiator = 1, .kind = REQUEST_FILL};
    struct request pending = {.initiator = 2, .kind = REQUEST_FILL};

    /* One warm-up read, then a write in service across the boundary. */
    metrics_try(&m, &dma, 0);
    metrics_admit(&m, &dma, CYCLE_NS);
    metrics_grant(&m, &dma, 2 * CYCLE_NS);
    CHECK(metrics_complete(&m, &dma, 8 * CYCLE_NS));
    dma.kind = REQUEST_DMA_WRITE;
    metrics_try(&m, &dma, 8 * CYCLE_NS);
    metrics_admit(&m, &dma, 9 * CYCLE_NS);
    metrics_grant(&m, &dma, 9 * CYCLE_NS);
    metrics_try(&m, &wb, 9 * CYCLE_NS);
    metrics_admit(&m, &wb, 9 * CYCLE_NS); /* Already queued at end of warm-up. */
    metrics_try(&m, &fill, 14 * CYCLE_NS);
    CHECK(metrics_complete(&m, &dma, 30 * CYCLE_NS));
    metrics_grant(&m, &wb, 30 * CYCLE_NS);
    metrics_admit(&m, &fill, 32 * CYCLE_NS);
    CHECK(metrics_complete(&m, &wb, 48 * CYCLE_NS));
    metrics_grant(&m, &fill, 50 * CYCLE_NS);
    metrics_try(&m, &dma, 60 * CYCLE_NS);
    metrics_admit(&m, &dma, 62 * CYCLE_NS);
    CHECK(metrics_complete(&m, &fill, 75 * CYCLE_NS));

    /* One request still queued, another in service when the timer fires. */
    metrics_try(&m, &pending, 78 * CYCLE_NS);
    metrics_admit(&m, &pending, 79 * CYCLE_NS);
    metrics_grant(&m, &dma, 80 * CYCLE_NS);
    metrics_stop(&m, 100 * CYCLE_NS);
    CHECK(metrics_complete(&m, &dma, 110 * CYCLE_NS));

    struct summary s;
    metrics_summarize(&m, NULL, 0, &s);
    CHECK(s.warmup_cycles == 10 && s.cycles == 90);
    CHECK(s.total.lifetime.admitted == 6 && s.total.lifetime.granted == 5);
    CHECK(s.total.lifetime.completed == 5 && s.total.completed == 3);
    CHECK(s.total.reads == 0 && s.total.writes == 1);
    CHECK(s.total.fills == 1 && s.total.write_backs == 1);
    CHECK(s.cpu_latency.samples == 1 && s.cpu_latency.mean == 61);
    CHECK(s.dma_latency.samples == 1 && s.dma_latency.mean == 22);
    CHECK(s.initiator[1].mean_queueing == 28.5 && s.initiator[1].max_queueing == 36);
    CHECK(s.initiator[1].mean_residence == 19.5);
    NEAR(s.total.mean_residence, 39.0 / 3);
    NEAR(s.mean_depth, (20.0 + 18 + 18 + 21) / 90);
    CHECK(s.max_depth == 2);
    NEAR(s.total.utilisation, 83.0 / 90);
    NEAR(s.initiator[0].utilisation, 40.0 / 90);
    NEAR(s.segment_utilisation[0], 65.0 / 90);
    NEAR(s.segment_utilisation[1], 18.0 / 90);
    NEAR(s.total.per_1000_cycles, 3000.0 / 90);
    NEAR(s.data_utilisation, 3.0 * BUS_DATA_BEATS / 90);
    NEAR(s.bytes_per_cycle, 3.0 * LINE_BYTES / 90);
    CHECK(s.peak_bytes_per_cycle == BUS_WIDTH_BYTES);
    NEAR(s.total.mean_nominal_service,
         (2.0 * bus_service_cycles(0) + bus_service_cycles(wb.address)) / 3);
    metrics_destroy(&m);
}

static void test_accesses(void)
{
    struct metrics m;
    metrics_init(&m, 0, 0);
    m.window.start_ns = 10 * CYCLE_NS;
    m.window.deadline_ns = 100 * CYCLE_NS;
    struct cpu_metrics cpus[2] = {0};
    struct request fill = {.tried_ns = 11 * CYCLE_NS, .completed_ns = 51 * CYCLE_NS};
    struct request victim = {.address = MEMORY_SEGMENT_BYTES};
    metrics_access(&cpus[0], &m.window, 9 * CYCLE_NS, NULL, NULL);
    metrics_access(&cpus[0], &m.window, 10 * CYCLE_NS, NULL, NULL);
    metrics_access(&cpus[0], &m.window, fill.completed_ns, &fill, &victim);
    metrics_access(&cpus[0], &m.window, 100 * CYCLE_NS, NULL, NULL);
    metrics_access(&cpus[1], &m.window, 20 * CYCLE_NS, NULL, NULL);
    metrics_access(&cpus[1], &m.window, 50 * CYCLE_NS, NULL, NULL);
    fill.tried_ns = 60 * CYCLE_NS;
    fill.completed_ns = 79 * CYCLE_NS;
    metrics_access(&cpus[1], &m.window, fill.completed_ns, &fill, NULL);
    metrics_stop(&m, 100 * CYCLE_NS);

    struct summary s;
    metrics_summarize(&m, cpus, 2, &s);
    CHECK(s.cpu[0].accesses == 2 && s.cpu[0].measured_amat == 21.5);
    CHECK(s.cpu[0].dirty_fraction == 1 && s.cpu[1].dirty_fraction == 0);
    CHECK(s.overall.accesses == 5 && s.overall.misses == 2 && s.overall.dirty_victims == 1);
    NEAR(s.overall.miss_rate, 0.4);
    NEAR(s.overall.dirty_fraction, 0.5);
    NEAR(s.overall.measured_amat, (5.0 + 2 + 40 + 19) / 5);
    NEAR(s.overall.formula_amat,
         (5.0 + 2 + 2 * bus_service_cycles(0) + bus_service_cycles(victim.address)) / 5);
    metrics_destroy(&m);
}

static void test_percentile(void)
{
    struct metrics m;
    metrics_init(&m, 0, 0);
    struct request dma = {.kind = REQUEST_DMA_READ};
    for (unsigned i = 0; i < 300; ++i) {
        uint64_t start = 320 * CYCLE_NS * i;
        metrics_try(&m, &dma, start);
        metrics_admit(&m, &dma, start);
        metrics_grant(&m, &dma, start + (300 - i) * CYCLE_NS);
        CHECK(metrics_complete(&m, &dma, start + (316 - i) * CYCLE_NS));
    }
    metrics_stop(&m, 300 * 320 * CYCLE_NS);
    struct summary s;
    for (int pass = 0; pass < 2; ++pass) {
        metrics_summarize(&m, NULL, 0, &s);
        CHECK(s.dma_latency.samples == 300 && s.dma_latency.maximum == 316);
        CHECK(s.dma_latency.mean == 166.5 && s.dma_latency.p95 == 301);
        NEAR(s.mean_depth, s.total.mean_residence * s.total.per_1000_cycles / 1000);
    }
    metrics_destroy(&m);
}

int main(void)
{
    test_window();
    test_intervals();
    test_accesses();
    test_percentile();
    puts("Warm-up, request intervals, occupancy, utilisation, AMAT and p95 tests passed.");
    return EXIT_SUCCESS;
}
