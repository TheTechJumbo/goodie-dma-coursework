/* Diagnostic build only. Time wake-ups independently of the busy-time counter. */
#define _POSIX_C_SOURCE 200809L
#include "../bus.h"

#include <assert.h>
#include <inttypes.h>
#include <stdio.h>
#include <time.h>

int __real_clock_nanosleep(clockid_t, int, const struct timespec *, struct timespec *);
bool __real_metrics_complete(struct metrics *, struct request *, uint64_t);
bool __real_bus_delay(struct bus *, uint64_t);
void __real_metrics_summarize(struct metrics *, const struct cpu_metrics [], int,
                              struct summary *);

/* One writer per set of counters. Main reads them only after all joins. */
static uint64_t target, wake, bus_late, transfers;
static uint64_t cpu_late, batches;

int __wrap_clock_nanosleep(clockid_t clock, int flags, const struct timespec *until,
                           struct timespec *remaining)
{
    int rc = __real_clock_nanosleep(clock, flags, until, remaining);
    if (rc == 0) {
        wake = monotonic_ns();
        target = until->tv_sec * 1000000000ULL + until->tv_nsec;
        assert(clock == CLOCK_MONOTONIC && flags == TIMER_ABSTIME && wake >= target);
    }
    return rc;
}

bool __wrap_metrics_complete(struct metrics *m, struct request *r, uint64_t now)
{
    assert(target == r->granted_ns + bus_service_cycles(r->address) * CYCLE_NS);
    if (now >= m->window.start_ns && now < m->end_ns) {
        bus_late += wake - target;
        ++transfers;
    }
    return __real_metrics_complete(m, r, now);
}

bool __wrap_bus_delay(struct bus *bus, uint64_t cycles)
{
    /* Isolate CPU batches only when there is one CPU and no DMA. */
    if (bus->queue.initiator_count != 1) {
        return __real_bus_delay(bus, cycles);
    }
    uint64_t start = monotonic_ns();
    bool done = __real_bus_delay(bus, cycles);
    uint64_t end = monotonic_ns();
    if (done && start >= bus->metrics.window.start_ns && end < bus->metrics.window.deadline_ns) {
        assert(end - start >= cycles * CYCLE_NS);
        cpu_late += end - start - cycles * CYCLE_NS;
        ++batches;
    }
    return done;
}

void __wrap_metrics_summarize(struct metrics *m, const struct cpu_metrics cpus[],
                              int count, struct summary *out)
{
    __real_metrics_summarize(m, cpus, count, out);
    assert(transfers == out->total.completed);
    if (transfers) {
        fprintf(stderr, "probe transfers=%" PRIu64 " late_cycles_per_transfer=%.6f\n",
                transfers, (double)bus_late / CYCLE_NS / transfers);
    }
    if (batches) {
        fprintf(stderr, "probe batches=%" PRIu64 " extra_cycles_per_batch=%.6f\n",
                batches, (double)cpu_late / CYCLE_NS / batches);
    }
}
