#include "../queue.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do {                                              \
    if (!(condition)) {                                                    \
        fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE);                                                \
    }                                                                      \
} while (0)

static void test_capacity(int depth)
{
    struct config config = {
        .cpu_count = 1, .dma_count = 0, .queue_depth = depth,
        .policy = ARBITRATION_FIFO,
    };
    struct request_queue queue;
    struct request requests[QUEUE_DEPTH_MAX + 1] = {0};
    CHECK(queue_init(&queue, &config));
    CHECK(queue_empty(&queue));
    CHECK(queue_grant(&queue) == NULL);

    for (int i = 0; i < depth; ++i) {
        CHECK(!queue_full(&queue));
        CHECK(queue_try_enqueue(&queue, &requests[i]));
        CHECK(!queue_empty(&queue));
        CHECK(!requests[i].high_priority);
        CHECK(requests[i].sequence == (uint64_t)i + 1);
    }
    CHECK(queue_full(&queue));
    CHECK(!queue_try_enqueue(&queue, &requests[depth]));
    CHECK(requests[depth].sequence == 0);
    CHECK(queue_grant(&queue) == &requests[0]);
    CHECK(!queue_full(&queue));
    CHECK(queue_try_enqueue(&queue, &requests[depth]));
    CHECK(requests[depth].sequence == (uint64_t)depth + 1);
    for (int i = 1; i <= depth; ++i) {
        CHECK(queue_grant(&queue) == &requests[i]);
    }
    CHECK(queue_empty(&queue));
    CHECK(queue_grant(&queue) == NULL);
}

static void test_invalid_input(void)
{
    struct config config = {
        .cpu_count = 1, .dma_count = 0, .policy = ARBITRATION_FIFO,
    };
    struct request_queue queue;
    CHECK(!queue_init(&queue, &config));
    config.queue_depth = QUEUE_DEPTH_MAX + 1;
    CHECK(!queue_init(&queue, &config));
    config.queue_depth = 2;
    CHECK(queue_init(&queue, &config));

    struct request request = {.initiator = 1, .kind = REQUEST_FILL};
    CHECK(!queue_try_enqueue(&queue, NULL));
    CHECK(!queue_try_enqueue(&queue, &request));
    request.initiator = 0;
    CHECK(queue_try_enqueue(&queue, &request));
    CHECK(!queue_try_enqueue(&queue, &request));
    CHECK(request.sequence == 1);
    CHECK(queue_grant(&queue) == &request);
    CHECK(queue_empty(&queue));
}

static void test_policy(enum arbitration_policy policy, const int expected[5])
{
    struct config config = {
        .cpu_count = 2, .dma_count = 2, .queue_depth = 5, .policy = policy,
    };
    struct request_queue queue;
    CHECK(queue_init(&queue, &config));
    /* Both classes arrive in reverse initiator order. After both DMA grants
     * under RR, the fill occupies an earlier slot than its write-back. */
    struct request requests[] = {
        {.initiator = 3, .kind = REQUEST_FILL},
        {.initiator = 1, .kind = REQUEST_DMA_WRITE},
        {.initiator = 2, .kind = REQUEST_WRITE_BACK},
        {.initiator = 0, .kind = REQUEST_DMA_READ},
        {.initiator = 2, .kind = REQUEST_FILL},
    };
    for (int i = 0; i < 5; ++i) {
        CHECK(queue_try_enqueue(&queue, &requests[i]));
        CHECK(requests[i].high_priority == (requests[i].initiator < 2));
    }
    for (int i = 0; i < 5; ++i) {
        CHECK(queue_grant(&queue) == &requests[expected[i]]);
    }
    CHECK(queue_empty(&queue));
}

static void test_round_robin_cursor(void)
{
    struct config config = {
        .cpu_count = 3, .dma_count = 1, .queue_depth = 3,
        .policy = ARBITRATION_ROUND_ROBIN,
    };
    struct request_queue queue, other;
    struct request dma = {.initiator = 0, .kind = REQUEST_DMA_READ};
    struct request cpu1 = {.initiator = 2, .kind = REQUEST_FILL};
    struct request cpu2 = {.initiator = 3, .kind = REQUEST_FILL};
    struct request other_dma = {.initiator = 0, .kind = REQUEST_DMA_READ};
    struct request other_cpu = {.initiator = 3, .kind = REQUEST_FILL};
    CHECK(queue_init(&queue, &config));
    CHECK(queue_init(&other, &config));
    CHECK(queue_try_enqueue(&queue, &dma));
    CHECK(queue_grant(&queue) == &dma);
    CHECK(queue_grant(&queue) == NULL);

    /* Starting a different queue must neither inherit nor reset the cursor. */
    CHECK(queue_try_enqueue(&other, &other_cpu));
    CHECK(queue_try_enqueue(&other, &other_dma));
    CHECK(queue_grant(&other) == &other_dma);
    CHECK(queue_grant(&other) == &other_cpu);

    CHECK(queue_try_enqueue(&queue, &dma));
    CHECK(queue_try_enqueue(&queue, &cpu2));
    CHECK(queue_try_enqueue(&queue, &cpu1));
    CHECK(queue_grant(&queue) == &cpu1); /* Skip idle CPU0. */
    CHECK(queue_grant(&queue) == &cpu2);
    CHECK(queue_try_enqueue(&queue, &cpu1));
    CHECK(queue_grant(&queue) == &dma);  /* Wrap after the last CPU. */
    CHECK(queue_grant(&queue) == &cpu1);
}

int main(void)
{
    test_capacity(QUEUE_DEPTH_MIN);
    test_capacity(QUEUE_DEPTH_MAX);
    test_invalid_input();
    test_policy(ARBITRATION_FIFO, (int[]){0, 1, 2, 3, 4});
    test_policy(ARBITRATION_PRIORITY, (int[]){1, 3, 0, 2, 4});
    test_policy(ARBITRATION_ROUND_ROBIN, (int[]){3, 1, 2, 0, 4});
    test_round_robin_cursor();
    puts("Queue and arbitration tests passed (fifo, priority, rr).");
    return EXIT_SUCCESS;
}
