#include "dma.h"
#include "rng.h"

void *dma_run(void *arg)
{
    struct dma *dma = arg;
    struct request *request = &dma->request;
    uint64_t *state = &dma->random_state;
    const unsigned idle_range = DMA_IDLE_CYCLES_MAX - DMA_IDLE_CYCLES_MIN + 1;

    while (bus_delay(dma->bus, DMA_IDLE_CYCLES_MIN + rng_draw(state, idle_range))) {
        bool write = rng_draw(state, 100) < DMA_WRITE_PERCENT;
        request->kind = write ? REQUEST_DMA_WRITE : REQUEST_DMA_READ;
        request->address = rng_draw(state, MEMORY_BYTES / LINE_BYTES) * LINE_BYTES;
        if (write) {
            line_make(&request->line, request->address, request->initiator,
                      dma->writes + 1);
        }

        if (!bus_submit(dma->bus, request) || !bus_wait(dma->bus, request)) {
            break;
        }
        /* memory_read checked the returned line before signalling completion. */
        if (request->result != MEMORY_OK) {
            bus_stop(dma->bus);
            break;
        }
        if (write) {
            ++dma->writes;
        } else {
            ++dma->reads;
        }
    }
    return NULL;
}
