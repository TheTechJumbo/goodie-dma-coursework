#define _POSIX_C_SOURCE 200809L

#include "bus.h"

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static bool succeeded(int rc, const char *operation)
{
    if (rc != 0) {
        fprintf(stderr, "%s: %s\n", operation, strerror(rc));
        return false;
    }
    return true;
}

static void check(int rc, const char *operation)
{
    if (!succeeded(rc, operation)) {
        exit(EXIT_FAILURE);
    }
}

#define TRY(call) succeeded((call), #call)
#define CHECK(call) check((call), #call)

static void destroy_channels(struct bus *bus, int completed_count)
{
    while (completed_count > 0) {
        --completed_count;
        CHECK(pthread_cond_destroy(&bus->completed[completed_count]));
    }
    CHECK(pthread_cond_destroy(&bus->not_full));
    CHECK(pthread_cond_destroy(&bus->not_empty));
    CHECK(pthread_mutex_destroy(&bus->mutex));
}

bool bus_init(struct bus *bus, const struct config *config)
{
    if (!queue_init(&bus->queue, config)) {
        fputs("Invalid bus configuration.\n", stderr);
        return false;
    }
    atomic_init(&bus->stopping, false);
    bus->failures = 0;
    bus->metrics_failed = false;
    bus->trace = config->trace;
    memory_init(&bus->memory);

    if (!TRY(pthread_mutex_init(&bus->mutex, NULL))) {
        return false;
    }
    if (!TRY(pthread_cond_init(&bus->not_empty, NULL))) {
        CHECK(pthread_mutex_destroy(&bus->mutex));
        return false;
    }
    if (!TRY(pthread_cond_init(&bus->not_full, NULL))) {
        CHECK(pthread_cond_destroy(&bus->not_empty));
        CHECK(pthread_mutex_destroy(&bus->mutex));
        return false;
    }
    int count = 0;
    while (count < bus->queue.initiator_count) {
        if (!TRY(pthread_cond_init(&bus->completed[count], NULL))) {
            goto fail;
        }
        ++count;
    }
    pthread_condattr_t attr;
    if (!TRY(pthread_condattr_init(&attr))) {
        goto fail;
    }
    bool ready = TRY(pthread_condattr_setclock(&attr, CLOCK_MONOTONIC)) &&
                 TRY(pthread_cond_init(&bus->stopped, &attr));
    CHECK(pthread_condattr_destroy(&attr));
    if (ready) {
        metrics_init(&bus->metrics, monotonic_ns(), config->timeout_seconds);
        return true;
    }

fail:
    destroy_channels(bus, count);
    return false;
}

void bus_destroy(struct bus *bus)
{
    metrics_destroy(&bus->metrics);
    CHECK(pthread_cond_destroy(&bus->stopped));
    destroy_channels(bus, bus->queue.initiator_count);
}

bool bus_accounted(const struct bus *bus)
{
    size_t queued[DMA_COUNT_MAX + CPU_COUNT_MAX] = {0};
    for (size_t i = 0; i < bus->queue.count; ++i) {
        ++queued[bus->queue.pending[i]->initiator];
    }
    for (int i = 0; i < bus->queue.initiator_count; ++i) {
        const struct request_counts *counts = &bus->metrics.initiator[i].lifetime;
        if (counts->admitted != counts->granted + queued[i] ||
            counts->granted != counts->completed) {
            return false;
        }
    }
    return true;
}

static void trace_request(const struct bus *bus, const struct request *request,
                          const char *event, uint64_t time, uint64_t sequence)
{
    static const char *const kinds[] = {
        [REQUEST_FILL] = "fill", [REQUEST_WRITE_BACK] = "write-back",
        [REQUEST_DMA_READ] = "dma-read", [REQUEST_DMA_WRITE] = "dma-write",
    };
    if (!bus->trace) {
        return;
    }
    bool dma = request->initiator < bus->queue.dma_count;
    int index = dma ? request->initiator : request->initiator - bus->queue.dma_count;
    fprintf(stderr, "trace cycle=%.3f event=%s initiator=%s%d attempt=%" PRIu64
            " sequence=%" PRIu64 " kind=%s address=0x%04" PRIx32 " queued=%zu\n",
            (double)(time - bus->metrics.window.origin_ns) / CYCLE_NS,
            event, dma ? "DMA" : "CPU", index, request->attempt, sequence,
            kinds[request->kind], request->address, bus->queue.count);
}

static void stop_locked(struct bus *bus)
{
    if (bus->stopping) {
        return;
    }
    bus->stopping = true;
    uint64_t now = monotonic_ns();
    metrics_stop(&bus->metrics, now);
    if (bus->trace) {
        for (size_t i = 0; i < bus->queue.count; ++i) {
            const struct request *pending = bus->queue.pending[i];
            trace_request(bus, pending, "abandon", now, pending->sequence);
        }
    }
    CHECK(pthread_cond_broadcast(&bus->stopped));
    CHECK(pthread_cond_broadcast(&bus->not_empty));
    CHECK(pthread_cond_broadcast(&bus->not_full));
    for (int i = 0; i < bus->queue.initiator_count; ++i) {
        CHECK(pthread_cond_broadcast(&bus->completed[i]));
    }
}

void bus_stop(struct bus *bus)
{
    CHECK(pthread_mutex_lock(&bus->mutex));
    stop_locked(bus);
    CHECK(pthread_mutex_unlock(&bus->mutex));
}

static struct timespec deadline(uint64_t ns)
{
    return (struct timespec){.tv_sec = ns / 1000000000, .tv_nsec = ns % 1000000000};
}

static void wait_until_locked(struct bus *bus, struct timespec until)
{
    while (!bus->stopping) {
        int rc = pthread_cond_timedwait(&bus->stopped, &bus->mutex, &until);
        if (rc == ETIMEDOUT) {
            break;
        }
        check(rc, "pthread_cond_timedwait");
    }
}

bool bus_delay(struct bus *bus, uint64_t cycles)
{
    struct timespec until = deadline(monotonic_ns() + cycles * CYCLE_NS);
    CHECK(pthread_mutex_lock(&bus->mutex));
    wait_until_locked(bus, until);
    bool running = !bus->stopping;
    CHECK(pthread_mutex_unlock(&bus->mutex));
    return running;
}

void bus_wait_timeout(struct bus *bus, unsigned seconds, bus_status_fn status, void *arg)
{
    const uint64_t second = 1000000000ULL;
    uint64_t origin = bus->metrics.window.origin_ns;
    uint64_t end = origin + seconds * second;
    uint64_t tick = origin + second;
    CHECK(pthread_mutex_lock(&bus->mutex));
    while (status && tick < end && !bus->stopping) {
        wait_until_locked(bus, deadline(tick));
        uint64_t now = monotonic_ns();
        if (bus->stopping || now >= end) {
            break;
        }
        size_t queued = bus->queue.count;
        uint64_t completed = 0;
        for (int i = 0; i < bus->queue.initiator_count; ++i) {
            completed += bus->metrics.initiator[i].lifetime.completed;
        }
        CHECK(pthread_mutex_unlock(&bus->mutex));
        status((double)(now - origin) / CYCLE_NS, queued, completed, arg);
        CHECK(pthread_mutex_lock(&bus->mutex));
        tick = origin + ((now - origin) / second + 1) * second;
    }
    wait_until_locked(bus, deadline(end));
    stop_locked(bus);
    CHECK(pthread_mutex_unlock(&bus->mutex));
}

bool bus_submit(struct bus *bus, struct request *request)
{
    uint64_t tried = monotonic_ns();
    CHECK(pthread_mutex_lock(&bus->mutex));
    if (!request || request->initiator < 0 || request->initiator >= bus->queue.initiator_count ||
        request->state == REQUEST_QUEUED || request->state == REQUEST_GRANTED) {
        CHECK(pthread_mutex_unlock(&bus->mutex));
        return false;
    }
    metrics_try(&bus->metrics, request, tried);
    request->attempt = bus->metrics.initiator[request->initiator].lifetime.tried;
    trace_request(bus, request, "attempt", tried, 0);
    while (!bus->stopping && queue_full(&bus->queue)) {
        CHECK(pthread_cond_wait(&bus->not_full, &bus->mutex));
    }
    bool sent = !bus->stopping && queue_try_enqueue(&bus->queue, request);
    if (sent) {
        request->state = REQUEST_QUEUED;
        metrics_admit(&bus->metrics, request, monotonic_ns());
        trace_request(bus, request, "admit", request->admitted_ns, request->sequence);
        CHECK(pthread_cond_signal(&bus->not_empty));
    } else if (bus->trace) {
        trace_request(bus, request, "reject", monotonic_ns(), 0);
    }
    CHECK(pthread_mutex_unlock(&bus->mutex));
    return sent;
}

bool bus_wait(struct bus *bus, struct request *request)
{
    CHECK(pthread_mutex_lock(&bus->mutex));
    /* A grant commits the bus to finish, even if the timer expires. */
    while (request->state == REQUEST_GRANTED ||
           (request->state == REQUEST_QUEUED && !bus->stopping)) {
        CHECK(pthread_cond_wait(&bus->completed[request->initiator], &bus->mutex));
    }
    bool done = request->state == REQUEST_COMPLETE;
    CHECK(pthread_mutex_unlock(&bus->mutex));
    return done;
}

/* No queue lock here. The bus exclusively owns memory and the granted line. */
static void service(struct bus *bus, struct request *request)
{
    uint64_t cycles = bus_service_cycles(request->address);
    struct timespec until = deadline(request->granted_ns + cycles * CYCLE_NS);
    int rc;
    do {
        rc = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &until, NULL);
    } while (rc == EINTR);
    check(rc, "clock_nanosleep");

    if (request->kind == REQUEST_DMA_WRITE || request->kind == REQUEST_WRITE_BACK) {
        request->result = memory_write(&bus->memory, request->address, &request->line);
    } else {
        request->result = memory_read(&bus->memory, request->address, &request->line);
    }
    if (request->result != MEMORY_OK) {
        ++bus->failures;
        fprintf(stderr, "Request %" PRIu64 " at 0x%04" PRIx32 ": %s\n",
                request->sequence, request->address,
                request->result == MEMORY_CORRUPT ? "corrupt line" : "invalid address");
    }
}

void *bus_run(void *arg)
{
    struct bus *bus = arg;
    CHECK(pthread_mutex_lock(&bus->mutex));
    while (!bus->stopping) {
        while (!bus->stopping && queue_empty(&bus->queue)) {
            CHECK(pthread_cond_wait(&bus->not_empty, &bus->mutex));
        }
        if (bus->stopping) {
            break;
        }
        struct request *request = queue_grant(&bus->queue);
        request->state = REQUEST_GRANTED;
        metrics_grant(&bus->metrics, request, monotonic_ns());
        trace_request(bus, request, "grant", request->granted_ns, request->sequence);
        CHECK(pthread_cond_signal(&bus->not_full));
        CHECK(pthread_mutex_unlock(&bus->mutex));

        service(bus, request);

        CHECK(pthread_mutex_lock(&bus->mutex));
        request->state = REQUEST_COMPLETE;
        if (!metrics_complete(&bus->metrics, request, monotonic_ns())) {
            bus->metrics_failed = true;
            stop_locked(bus);
        }
        trace_request(bus, request, "complete", request->completed_ns, request->sequence);
        CHECK(pthread_cond_signal(&bus->completed[request->initiator]));
    }
    CHECK(pthread_mutex_unlock(&bus->mutex));
    return NULL;
}
