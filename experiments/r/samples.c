/* Experiment-only linker wrapper. The workers have joined before this call. */
#include "metrics.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

void __real_metrics_summarize(struct metrics *, const struct cpu_metrics [],
                              int, struct summary *);

void __wrap_metrics_summarize(struct metrics *m, const struct cpu_metrics cpus[],
                              int count, struct summary *out)
{
    __real_metrics_summarize(m, cpus, count, out);
    /* The simulator sorts in place. Save the exact samples before destruction. */
    FILE *file = fopen("dma_ns.txt", "w");
    if (!file) {
        perror("dma_ns.txt");
        exit(EXIT_FAILURE);
    }
    for (size_t i = 0; i < m->dma.count; ++i) {
        if (fprintf(file, "%" PRIu64 "\n", m->dma.values_ns[i]) < 0) {
            perror("write DMA samples");
            exit(EXIT_FAILURE);
        }
    }
    if (fclose(file) != 0) {
        perror("close DMA samples");
        exit(EXIT_FAILURE);
    }
}
