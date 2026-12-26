#ifndef BUS_H
#define BUS_H

#include "metrics.h"

#include <pthread.h>
#include <stdatomic.h>

struct bus {
    /* The sole lock guards the queue, stop broadcasts and request transitions.
     * Each condition uses this mutex. There is no lock nesting. */
    pthread_mutex_t mutex;
    pthread_cond_t not_empty, not_full, stopped;
    pthread_cond_t completed[DMA_COUNT_MAX + CPU_COUNT_MAX];
    struct request_queue queue;
    struct metrics metrics;
    bool trace; /* Immutable after initialisation. */
    /* Set under mutex. CPUs can also check between private hits without locking. */
    atomic_bool stopping;

    /* Bus thread only until it is joined. */
    struct memory memory;
    uint64_t failures;
    bool metrics_failed;
};

bool bus_init(struct bus *bus, const struct config *config);
void *bus_run(void *arg);
void bus_stop(struct bus *bus);
typedef void (*bus_status_fn)(double elapsed_cycles, size_t queued, uint64_t completed, void *arg);
void bus_wait_timeout(struct bus *bus, unsigned seconds, bus_status_fn status, void *arg);
void bus_destroy(struct bus *bus);
/* Compare lifetime counts with the actual queue after all threads join. */
bool bus_accounted(const struct bus *bus);

/* Submit transfers ownership until completion. Waiting for a CPU fill also
 * establishes completion of its preceding posted write-back. Use a separate
 * request for each outstanding transfer and keep it alive through joins.
 * False means no admission or an abandoned request at shutdown. */
bool bus_submit(struct bus *bus, struct request *request);
bool bus_wait(struct bus *bus, struct request *request);

/* Sleep for a whole idle interval. False if interrupted by shutdown. */
bool bus_delay(struct bus *bus, uint64_t cycles);

#endif
