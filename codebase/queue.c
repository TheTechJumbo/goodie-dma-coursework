#include "queue.h"

bool queue_init(struct request_queue *queue, const struct config *config)
{
    if (config->queue_depth < QUEUE_DEPTH_MIN || config->queue_depth > QUEUE_DEPTH_MAX ||
        config->cpu_count < CPU_COUNT_MIN || config->cpu_count > CPU_COUNT_MAX ||
        config->dma_count < DMA_COUNT_MIN || config->dma_count > DMA_COUNT_MAX ||
        (config->policy != ARBITRATION_FIFO && config->policy != ARBITRATION_PRIORITY &&
         config->policy != ARBITRATION_ROUND_ROBIN)) {
        return false;
    }

    *queue = (struct request_queue){
        .capacity = (size_t)config->queue_depth,
        .dma_count = config->dma_count,
        .initiator_count = config->dma_count + config->cpu_count,
        .policy = config->policy,
        .rr_next = 0,
        .next_sequence = 1,
    };
    return true;
}

bool queue_empty(const struct request_queue *queue)
{
    return queue->count == 0;
}

bool queue_full(const struct request_queue *queue)
{
    return queue->count == queue->capacity;
}

bool queue_try_enqueue(struct request_queue *queue, struct request *request)
{
    if (queue_full(queue) || request == NULL || request->initiator < 0 ||
        request->initiator >= queue->initiator_count) {
        return false;
    }
    for (size_t i = 0; i < queue->count; ++i) {
        if (queue->pending[i] == request) {
            return false;
        }
    }

    request->high_priority = request->initiator < queue->dma_count;
    request->sequence = queue->next_sequence++;
    queue->pending[queue->count++] = request;
    return true;
}

/* Smaller ranks win. A CPU's posted write-back and fill have equal rank,
 * so the admission sequence always gives the earlier write-back the bus. */
static int rank(const struct request_queue *queue, const struct request *request)
{
    if (queue->policy == ARBITRATION_PRIORITY) {
        return request->high_priority ? 0 : 1;
    }
    if (queue->policy == ARBITRATION_ROUND_ROBIN) {
        int distance = request->initiator - queue->rr_next;
        return distance < 0 ? distance + queue->initiator_count : distance;
    }
    return 0; /* FIFO */
}

struct request *queue_grant(struct request_queue *queue)
{
    if (queue_empty(queue)) {
        return NULL;
    }

    size_t best = 0;
    int best_rank = rank(queue, queue->pending[best]);
    for (size_t i = 1; i < queue->count; ++i) {
        int candidate_rank = rank(queue, queue->pending[i]);
        if (candidate_rank < best_rank ||
            (candidate_rank == best_rank &&
             queue->pending[i]->sequence < queue->pending[best]->sequence)) {
            best = i;
            best_rank = candidate_rank;
        }
    }

    struct request *winner = queue->pending[best];
    if (queue->policy == ARBITRATION_ROUND_ROBIN) {
        queue->rr_next = (winner->initiator + 1) % queue->initiator_count;
    }
    /* Fill the hole with the last pointer. Age is independent of slot order. */
    queue->pending[best] = queue->pending[--queue->count];
    queue->pending[queue->count] = NULL;
    return winner;
}
