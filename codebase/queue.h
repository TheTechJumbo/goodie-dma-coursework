#ifndef QUEUE_H
#define QUEUE_H

#include "config.h"
#include "memory.h"
#include "params.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum request_kind {
    REQUEST_FILL,
    REQUEST_WRITE_BACK,
    REQUEST_DMA_READ,
    REQUEST_DMA_WRITE,
};

/* The threaded bus guards these transitions with its queue mutex. */
enum request_state {
    REQUEST_IDLE,
    REQUEST_QUEUED,
    REQUEST_GRANTED,
    REQUEST_COMPLETE,
};

struct request {
    int initiator; /* DMA d uses d, CPU c uses dma_count + c. */
    enum request_kind kind;
    bool high_priority; /* Set on admission, as is sequence. */
    uint64_t sequence, attempt;
    uint64_t tried_ns, admitted_ns, granted_ns, completed_ns;

    uint32_t address;
    struct memory_line line; /* Write payload or read response. */
    enum request_state state;
    enum memory_result result; /* Valid only after completion. */
};

/* Nonblocking core. Shared callers must hold the queue mutex for all access. */
struct request_queue {
    struct request *pending[QUEUE_DEPTH_MAX];
    size_t count;
    size_t capacity;
    int dma_count;
    int initiator_count;
    enum arbitration_policy policy;
    int rr_next;
    uint64_t next_sequence;
};

bool queue_init(struct request_queue *queue, const struct config *config);
bool queue_empty(const struct request_queue *queue);
bool queue_full(const struct request_queue *queue);

/* Requests remain caller-owned. Do not reuse one until service completes.
 * A full queue, invalid initiator or missing/duplicate request returns false
 * without changing either the request or the queue. */
bool queue_try_enqueue(struct request_queue *queue, struct request *request);

/* Remove and return the winning request, or NULL if empty. */
struct request *queue_grant(struct request_queue *queue);

#endif
