#define _POSIX_C_SOURCE 200809L

#include "../cpu.h"
#include "../dma.h"

#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(condition) do {                                              \
    if (!(condition)) {                                                    \
        fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE);                                                \
    }                                                                      \
} while (0)

static struct bus bus;
static const struct config config = {
    .cpu_count = 1, .dma_count = 1, .queue_depth = 1, .policy = ARBITRATION_FIFO,
};

/* Test-only link wrappers expose actual wait points. The test never guesses
 * whether another thread has blocked from elapsed host time. */
static sem_t full, waiting, servicing, resume, posted, rewaiting;
static struct cpu cpu;
static sem_t *shutdown_waiters;
static bool fail_allocation;

void *__real_realloc(void *, size_t);
void *__wrap_realloc(void *ptr, size_t bytes)
{
    return fail_allocation ? NULL : __real_realloc(ptr, bytes);
}

static void report_wait(void)
{
    /* A spurious wake-up must not count the same thread twice. */
    static _Thread_local bool reported;
    if (shutdown_waiters && !reported) {
        CHECK(sem_post(shutdown_waiters) == 0);
        reported = true;
    }
}

int __real_pthread_cond_wait(pthread_cond_t *, pthread_mutex_t *);
int __wrap_pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *mutex)
{
    if (shutdown_waiters) {
        report_wait();
    } else if (condition == &bus.not_full) {
        CHECK(sem_post(&full) == 0);
    } else if (condition == &bus.completed[0] && bus.queue.dma_count == 0) {
        if (cpu.write_back.state == REQUEST_COMPLETE) {
            CHECK(sem_post(&rewaiting) == 0);
        } else {
            CHECK(sem_post(&posted) == 0);
        }
    } else if (condition == &bus.completed[1]) {
        CHECK(sem_post(&waiting) == 0);
    }
    return __real_pthread_cond_wait(condition, mutex);
}

int __real_pthread_cond_timedwait(pthread_cond_t *, pthread_mutex_t *, const struct timespec *);
int __wrap_pthread_cond_timedwait(pthread_cond_t *condition, pthread_mutex_t *mutex,
                                  const struct timespec *until)
{
    report_wait();
    return __real_pthread_cond_timedwait(condition, mutex, until);
}

int __real_clock_nanosleep(clockid_t, int, const struct timespec *, struct timespec *);
int __wrap_clock_nanosleep(clockid_t clock, int flags, const struct timespec *until,
                           struct timespec *remaining)
{
    CHECK(sem_post(&servicing) == 0);
    CHECK(sem_wait(&resume) == 0);
    return __real_clock_nanosleep(clock, flags, until, remaining);
}

static void *send_fill(void *arg)
{
    struct request *fill = arg;
    CHECK(bus_submit(&bus, fill));
    CHECK(bus_wait(&bus, fill));
    CHECK(fill->result == MEMORY_OK);
    return NULL;
}

static void test_channels(void)
{
    CHECK(bus_init(&bus, &config));
    struct request write = {.kind = REQUEST_DMA_WRITE, .address = 0x8000};
    struct request fill = {.initiator = 1, .kind = REQUEST_FILL, .address = 0x8000};
    line_make(&write.line, write.address, write.initiator, 1);
    CHECK(bus_submit(&bus, &write));

    pthread_t sender, arbiter;
    CHECK(pthread_create(&sender, NULL, send_fill, &fill) == 0);
    CHECK(sem_wait(&full) == 0); /* No consumer yet, so admission must block. */
    CHECK(pthread_create(&arbiter, NULL, bus_run, &bus) == 0);
    CHECK(sem_wait(&servicing) == 0);
    CHECK(sem_wait(&waiting) == 0); /* Admission during the first transfer. */
    CHECK(pthread_mutex_lock(&bus.mutex) == 0);
    CHECK(write.state == REQUEST_GRANTED && fill.state == REQUEST_QUEUED);
    CHECK(write.sequence == 1 && fill.sequence == 2);
    CHECK(fill.tried_ns <= write.granted_ns && write.granted_ns <= fill.admitted_ns);
    CHECK(pthread_mutex_unlock(&bus.mutex) == 0);
    CHECK(!bus_submit(&bus, &write)); /* Cannot reuse a grant. */
    CHECK(sem_post(&resume) == 0);

    CHECK(sem_wait(&servicing) == 0);
    CHECK(bus_wait(&bus, &write)); /* Completion already signalled. */
    CHECK(write.result == MEMORY_OK);
    CHECK(bus_submit(&bus, &write)); /* Reuse only after completion. */
    bus_stop(&bus);
    CHECK(!bus_wait(&bus, &write)); /* Queued work is abandoned. */
    CHECK(!bus_submit(&bus, &write));
    CHECK(sem_post(&resume) == 0); /* Granted work must still finish. */
    CHECK(pthread_join(arbiter, NULL) == 0);
    CHECK(pthread_join(sender, NULL) == 0);
    CHECK(memcmp(&write.line, &fill.line, sizeof fill.line) == 0);
    CHECK(bus.failures == 0);
    CHECK(fill.admitted_ns <= fill.granted_ns && fill.granted_ns <= fill.completed_ns);
    CHECK(bus.metrics.initiator[1].lifetime.completed == 1);
    CHECK(bus.metrics.initiator[1].completed == 0); /* Granted before stop, drained later. */
    CHECK(bus_accounted(&bus));
    ++bus.metrics.initiator[0].lifetime.granted;
    CHECK(!bus_accounted(&bus));
    bus_destroy(&bus);
}

static void test_no_sample_storage(void)
{
    CHECK(bus_init(&bus, &config));
    struct request read = {.kind = REQUEST_DMA_READ};
    CHECK(bus_submit(&bus, &read));
    pthread_t arbiter;
    fail_allocation = true;
    CHECK(pthread_create(&arbiter, NULL, bus_run, &bus) == 0);
    CHECK(sem_wait(&servicing) == 0);
    CHECK(sem_post(&resume) == 0);
    CHECK(bus_wait(&bus, &read));
    CHECK(pthread_join(arbiter, NULL) == 0);
    fail_allocation = false;
    CHECK(bus.stopping && bus.metrics_failed && bus_accounted(&bus));
    bus_destroy(&bus);
}

static void *conflicting_load(void *arg)
{
    CHECK(cpu_access(arg, 0x9a74, false));
    return NULL;
}

static void test_posted_miss(enum arbitration_policy policy)
{
    struct config options = {.cpu_count = 1, .queue_depth = 2, .policy = policy};
    CHECK(sem_init(&posted, 0, 0) == 0);
    CHECK(sem_init(&rewaiting, 0, 0) == 0);
    CHECK(bus_init(&bus, &options));
    cpu_init(&cpu, &bus, 0, 0);
    struct cache_entry *victim = &cpu.cache[41];
    victim->valid = victim->dirty = true;
    victim->tag = 3;
    line_make(&victim->line, 0x3a40, 0, 1);

    pthread_t sender, arbiter;
    CHECK(pthread_create(&sender, NULL, conflicting_load, &cpu) == 0);
    CHECK(sem_wait(&posted) == 0);
    /* With no consumer, both requests must already be in the queue. */
    CHECK(pthread_mutex_lock(&bus.mutex) == 0);
    CHECK(cpu.write_back.state == REQUEST_QUEUED && cpu.fill.state == REQUEST_QUEUED);
    CHECK(cpu.write_back.sequence < cpu.fill.sequence);
    CHECK(pthread_mutex_unlock(&bus.mutex) == 0);

    CHECK(pthread_create(&arbiter, NULL, bus_run, &bus) == 0);
    CHECK(sem_wait(&servicing) == 0);
    CHECK(pthread_mutex_lock(&bus.mutex) == 0);
    CHECK(cpu.write_back.state == REQUEST_GRANTED && cpu.fill.state == REQUEST_QUEUED);
    CHECK(pthread_mutex_unlock(&bus.mutex) == 0);
    CHECK(sem_post(&resume) == 0);

    CHECK(sem_wait(&servicing) == 0);
    CHECK(sem_wait(&rewaiting) == 0); /* Write-back signal cannot finish the fill. */
    CHECK(pthread_mutex_lock(&bus.mutex) == 0);
    CHECK(cpu.write_back.state == REQUEST_COMPLETE && cpu.fill.state == REQUEST_GRANTED);
    CHECK(pthread_mutex_unlock(&bus.mutex) == 0);
    CHECK(sem_post(&resume) == 0);
    CHECK(pthread_join(sender, NULL) == 0);
    bus_stop(&bus);
    CHECK(pthread_join(arbiter, NULL) == 0);
    CHECK(cpu.fill.state == REQUEST_COMPLETE && bus.failures == 0);
    CHECK(cpu.measured.accesses == 1 && cpu.measured.dirty_victims == 1);
    CHECK(bus.metrics.cpu.count == 1 && bus.metrics.initiator[0].completed == 2);
    CHECK(cpu.measured.fill_latency_ns == bus.metrics.cpu.sum_ns);
    CHECK(bus_accounted(&bus));
    CHECK(!victim->dirty && line_valid(&victim->line, 0x9a40));
    struct memory_line copy;
    CHECK(memory_read(&bus.memory, 0x3a40, &copy) == MEMORY_OK);
    CHECK(copy.writer == 0 && copy.sequence == 1);
    CHECK(sem_destroy(&rewaiting) == 0);
    CHECK(sem_destroy(&posted) == 0);
    bus_destroy(&bus);
}

static void test_dma(void)
{
    CHECK(bus_init(&bus, &config));
    struct dma dma = {.bus = &bus, .random_state = 0};
    pthread_t engine, arbiter;
    CHECK(pthread_create(&arbiter, NULL, bus_run, &bus) == 0);
    CHECK(pthread_create(&engine, NULL, dma_run, &dma) == 0);

    /* Seed zero yields six writes followed by a read. Stop at a grant so
     * the tested prefix does not depend on scheduling or sleep overshoot. */
    const uint32_t addresses[] = {0x53c0, 0xba80, 0xb0c0, 0xbd80, 0x4640, 0xe180, 0xb5c0};
    for (unsigned i = 0; i < sizeof addresses / sizeof addresses[0]; ++i) {
        CHECK(sem_wait(&servicing) == 0);
        const struct request *request = &dma.request;
        CHECK(request->high_priority && request->initiator == 0);
        CHECK(request->address == addresses[i]);
        CHECK(request->sequence == i + 1);
        if (i < 6) {
            CHECK(request->kind == REQUEST_DMA_WRITE);
            CHECK(line_valid(&request->line, addresses[i]));
            CHECK(request->line.writer == 0 && request->line.sequence == i + 1);
        } else {
            CHECK(request->kind == REQUEST_DMA_READ);
            bus_stop(&bus);
        }
        CHECK(sem_post(&resume) == 0);
    }
    CHECK(pthread_join(engine, NULL) == 0);
    CHECK(pthread_join(arbiter, NULL) == 0);
    CHECK(bus.failures == 0 && dma.writes == 6 && dma.reads == 1);
    CHECK(bus.metrics.dma.count == 6 && bus.metrics.initiator[0].lifetime.completed == 7);
    CHECK(line_valid(&dma.request.line, addresses[6]));
    CHECK(dma.request.line.writer == INITIAL_WRITER);
    bus_destroy(&bus);
}

static void *long_delay(void *arg)
{
    CHECK(!bus_delay(arg, 60000000 / CYCLE_MICROSECONDS + 1));
    return NULL;
}

static void *submit_until_stop(void *arg)
{
    struct request *request = arg;
    if (bus_submit(&bus, request)) {
        CHECK(!bus_wait(&bus, request));
    }
    return NULL;
}

static void test_stop_waiters(void)
{
    sem_t blocked;
    CHECK(sem_init(&blocked, 0, 0) == 0);
    shutdown_waiters = &blocked;

    /* Empty queue: the arbiter and both timed sleepers must wake. */
    CHECK(bus_init(&bus, &config));
    pthread_t arbiter, first, second;
    CHECK(pthread_create(&arbiter, NULL, bus_run, &bus) == 0);
    CHECK(pthread_create(&first, NULL, long_delay, &bus) == 0);
    CHECK(pthread_create(&second, NULL, long_delay, &bus) == 0);
    for (int i = 0; i < 3; ++i) {
        CHECK(sem_wait(&blocked) == 0);
    }
    bus_stop(&bus);
    CHECK(pthread_join(arbiter, NULL) == 0);
    CHECK(pthread_join(first, NULL) == 0);
    CHECK(pthread_join(second, NULL) == 0);
    bus_destroy(&bus);

    /* No consumer: one owner waits for completion, all others for space. */
    struct config options = config;
    options.cpu_count = CPU_COUNT_MAX;
    options.dma_count = DMA_COUNT_MAX;
    CHECK(bus_init(&bus, &options));
    enum { count = CPU_COUNT_MAX + DMA_COUNT_MAX };
    pthread_t workers[count];
    struct request requests[count] = {0};
    for (int i = count - 1; i >= 0; --i) {
        requests[i].initiator = i;
        CHECK(pthread_create(&workers[i], NULL, submit_until_stop, &requests[i]) == 0);
        CHECK(sem_wait(&blocked) == 0);
    }
    bus_wait_timeout(&bus, 0, NULL, NULL);
    for (int i = 0; i < count; ++i) {
        CHECK(pthread_join(workers[i], NULL) == 0);
        CHECK(requests[i].state == (i == count - 1 ? REQUEST_QUEUED : REQUEST_IDLE));
    }
    bus_destroy(&bus);
    shutdown_waiters = NULL;
    CHECK(sem_destroy(&blocked) == 0);
}

int main(void)
{
    CHECK(sem_init(&full, 0, 0) == 0);
    CHECK(sem_init(&waiting, 0, 0) == 0);
    CHECK(sem_init(&servicing, 0, 0) == 0);
    CHECK(sem_init(&resume, 0, 0) == 0);
    test_channels();
    test_no_sample_storage();
    test_posted_miss(ARBITRATION_FIFO);
    test_posted_miss(ARBITRATION_PRIORITY);
    test_posted_miss(ARBITRATION_ROUND_ROBIN);
    test_dma();
    test_stop_waiters();
    CHECK(sem_destroy(&resume) == 0);
    CHECK(sem_destroy(&servicing) == 0);
    CHECK(sem_destroy(&waiting) == 0);
    CHECK(sem_destroy(&full) == 0);
    puts("Bus admission, posted write-back, fill completion, shutdown and seeded DMA tests passed.");
    return EXIT_SUCCESS;
}
