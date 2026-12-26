#ifndef DMA_H
#define DMA_H

#include "bus.h"

/* Allocated by main. Only the DMA thread updates its random state and
 * counters, which main can inspect after joining. */
struct dma {
    struct bus *bus;
    struct request request;
    uint64_t random_state;
    uint64_t reads, writes;
};

void *dma_run(void *arg);

#endif
