#define _POSIX_C_SOURCE 200809L

#include "metrics.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

uint64_t monotonic_ns(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    return now.tv_sec * 1000000000ULL + now.tv_nsec;
}

void metrics_init(struct metrics *m, uint64_t origin_ns, unsigned seconds)
{
    uint64_t duration = seconds * 1000000000ULL;
    uint64_t warmup = WARMUP_CYCLES * CYCLE_NS;
    if (warmup > duration / 2) {
        warmup = duration / 2;
    }
    /* Standalone bus tests have no timeout. */
    uint64_t deadline = seconds ? origin_ns + duration : UINT64_MAX;
    *m = (struct metrics){
        .window = {origin_ns, origin_ns + warmup, deadline},
        .last_change_ns = origin_ns, .end_ns = deadline,
    };
}

void metrics_destroy(struct metrics *m)
{
    free(m->cpu.values_ns);
    free(m->dma.values_ns);
    *m = (struct metrics){0};
}

static uint64_t overlap(const struct metrics *m, uint64_t from, uint64_t until)
{
    if (from < m->window.start_ns) {
        from = m->window.start_ns;
    }
    if (until > m->end_ns) {
        until = m->end_ns;
    }
    return until > from ? until - from : 0;
}

/* Integrate the *old* depth, including intervals crossing either boundary. */
static void change_depth(struct metrics *m, uint64_t now, size_t next)
{
    uint64_t elapsed = overlap(m, m->last_change_ns, now);
    m->queue_area_ns += elapsed * m->depth;
    if (elapsed && m->depth > m->max_depth) {
        m->max_depth = m->depth;
    }
    m->last_change_ns = now;
    m->depth = next;
    if (now >= m->window.start_ns && now < m->end_ns && next > m->max_depth) {
        m->max_depth = next;
    }
}

void metrics_stop(struct metrics *m, uint64_t now)
{
    if (now < m->end_ns) {
        m->end_ns = now;
    }
    change_depth(m, now, m->depth);
}

void metrics_try(struct metrics *m, struct request *r, uint64_t tried_ns)
{
    r->tried_ns = tried_ns;
    r->admitted_ns = r->granted_ns = r->completed_ns = 0;
    ++m->initiator[r->initiator].lifetime.tried;
}

void metrics_admit(struct metrics *m, struct request *r, uint64_t now)
{
    r->admitted_ns = now;
    ++m->initiator[r->initiator].lifetime.admitted;
    change_depth(m, now, m->depth + 1);
}

void metrics_grant(struct metrics *m, struct request *r, uint64_t now)
{
    r->granted_ns = now;
    ++m->initiator[r->initiator].lifetime.granted;
    change_depth(m, now, m->depth - 1);
}

static bool sample(struct latencies *samples, uint64_t ns)
{
    if (samples->count == samples->capacity) {
        size_t capacity = samples->capacity ? samples->capacity * 2 : 256;
        uint64_t *values = realloc(samples->values_ns, capacity * sizeof *values);
        if (!values) {
            return false;
        }
        samples->values_ns = values;
        samples->capacity = capacity;
    }
    samples->values_ns[samples->count++] = ns;
    samples->sum_ns += ns;
    return true;
}

bool metrics_complete(struct metrics *m, struct request *r, uint64_t now)
{
    r->completed_ns = now;
    struct traffic *t = &m->initiator[r->initiator];
    ++t->lifetime.completed;
    uint64_t busy = overlap(m, r->granted_ns, now);
    t->busy_ns += busy;
    int segment = memory_segment(r->address);
    if (segment >= 0) {
        m->segment_busy_ns[segment] += busy;
    }

    /* Choose one cohort for throughput, both waits and latency. Never
     * shorten a request's latency just because it started in warm-up. */
    if (now < m->window.start_ns || now >= m->end_ns) {
        return true;
    }
    ++t->completed;
    t->nominal_cycles += bus_service_cycles(r->address);
    uint64_t queueing = r->granted_ns - r->tried_ns;
    t->queueing_ns += queueing;
    if (queueing > t->max_queueing_ns) {
        t->max_queueing_ns = queueing;
    }
    t->residence_ns += r->granted_ns - r->admitted_ns;

    switch (r->kind) {
    case REQUEST_WRITE_BACK:
        ++t->write_backs;
        break;
    case REQUEST_FILL:
        ++t->fills;
        return sample(&m->cpu, now - r->tried_ns);
    case REQUEST_DMA_READ:
    case REQUEST_DMA_WRITE:
        t->reads += r->kind == REQUEST_DMA_READ;
        t->writes += r->kind == REQUEST_DMA_WRITE;
        return sample(&m->dma, now - r->tried_ns);
    }
    return true;
}

void metrics_access(struct cpu_metrics *cpu, const struct measurement_window *window,
                    uint64_t finished_ns, const struct request *fill,
                    const struct request *victim)
{
    if (finished_ns < window->start_ns || finished_ns >= window->deadline_ns) {
        return;
    }
    ++cpu->accesses;
    if (fill) {
        ++cpu->misses;
        cpu->fill_latency_ns += fill->completed_ns - fill->tried_ns;
        cpu->nominal_cycles += bus_service_cycles(fill->address);
        if (victim) {
            ++cpu->dirty_victims;
            cpu->nominal_cycles += bus_service_cycles(victim->address);
        }
    }
}

static double ratio(double numerator, double denominator)
{
    return denominator ? numerator / denominator : 0;
}

static int compare_ns(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static struct latency_summary latency_summary(struct latencies *l)
{
    size_t n = l->count;
    if (n == 0) {
        return (struct latency_summary){0};
    }
    qsort(l->values_ns, n, sizeof *l->values_ns, compare_ns);
    return (struct latency_summary){
        .samples = n,
        .mean = (double)l->sum_ns / n / CYCLE_NS,
        .p95 = (double)l->values_ns[n - n / 20 - 1] / CYCLE_NS, /* ceil(.95 n) */
        .maximum = (double)l->values_ns[n - 1] / CYCLE_NS,
    };
}

static void add_traffic(struct traffic *total, const struct traffic *t)
{
    total->lifetime.tried += t->lifetime.tried;
    total->lifetime.admitted += t->lifetime.admitted;
    total->lifetime.granted += t->lifetime.granted;
    total->lifetime.completed += t->lifetime.completed;
    total->completed += t->completed;
    total->fills += t->fills;
    total->write_backs += t->write_backs;
    total->reads += t->reads;
    total->writes += t->writes;
    total->busy_ns += t->busy_ns;
    total->nominal_cycles += t->nominal_cycles;
    total->queueing_ns += t->queueing_ns;
    if (t->max_queueing_ns > total->max_queueing_ns) {
        total->max_queueing_ns = t->max_queueing_ns;
    }
    total->residence_ns += t->residence_ns;
}

static struct traffic_summary traffic_summary(const struct traffic *t, double cycles)
{
    return (struct traffic_summary){
        .lifetime = t->lifetime,
        .completed = t->completed, .fills = t->fills, .write_backs = t->write_backs,
        .reads = t->reads, .writes = t->writes,
        .per_1000_cycles = ratio(t->completed * 1000.0, cycles),
        .utilisation = ratio(t->busy_ns, cycles * CYCLE_NS),
        .mean_nominal_service = ratio(t->nominal_cycles, t->completed),
        .mean_queueing = ratio(t->queueing_ns, t->completed) / CYCLE_NS,
        .max_queueing = (double)t->max_queueing_ns / CYCLE_NS,
        .mean_residence = ratio(t->residence_ns, t->completed) / CYCLE_NS,
    };
}

static struct cpu_summary cpu_summary(const struct cpu_metrics *cpu)
{
    double base = cpu->accesses * CACHE_LOOKUP_CYCLES + cpu->misses * FILL_DELIVERY_CYCLES;
    double latency = (double)cpu->fill_latency_ns / CYCLE_NS;
    return (struct cpu_summary){
        .accesses = cpu->accesses, .misses = cpu->misses, .dirty_victims = cpu->dirty_victims,
        .miss_rate = ratio(cpu->misses, cpu->accesses),
        .dirty_fraction = ratio(cpu->dirty_victims, cpu->misses),
        .measured_amat = ratio(base + latency, cpu->accesses),
        .formula_amat = ratio(base + cpu->nominal_cycles, cpu->accesses),
    };
}

void metrics_summarize(struct metrics *m, const struct cpu_metrics cpus[],
                       int cpu_count, struct summary *out)
{
    double elapsed = overlap(m, m->window.origin_ns, m->end_ns);
    *out = (struct summary){
        .warmup_cycles = (double)(m->window.start_ns - m->window.origin_ns) / CYCLE_NS,
        .cycles = elapsed / CYCLE_NS,
        .peak_bytes_per_cycle = BUS_WIDTH_BYTES,
        .mean_depth = ratio(m->queue_area_ns, elapsed), .max_depth = m->max_depth,
        .cpu_latency = latency_summary(&m->cpu), .dma_latency = latency_summary(&m->dma),
    };
    struct traffic total = {0};
    for (int i = 0; i < DMA_COUNT_MAX + CPU_COUNT_MAX; ++i) {
        add_traffic(&total, &m->initiator[i]);
        out->initiator[i] = traffic_summary(&m->initiator[i], out->cycles);
    }
    out->total = traffic_summary(&total, out->cycles);
    out->bytes_per_cycle = ratio(total.completed * LINE_BYTES, out->cycles);
    out->data_utilisation = ratio(total.completed * BUS_DATA_BEATS, out->cycles);
    for (int i = 0; i < MEMORY_SEGMENT_COUNT; ++i) {
        out->segment_utilisation[i] = ratio(m->segment_busy_ns[i], elapsed);
    }

    struct cpu_metrics all = {0};
    for (int i = 0; i < cpu_count; ++i) {
        out->cpu[i] = cpu_summary(&cpus[i]);
        all.accesses += cpus[i].accesses;
        all.misses += cpus[i].misses;
        all.dirty_victims += cpus[i].dirty_victims;
        all.fill_latency_ns += cpus[i].fill_latency_ns;
        all.nominal_cycles += cpus[i].nominal_cycles;
    }
    out->overall = cpu_summary(&all);
}
