#ifndef OUTPUT_H
#define OUTPUT_H

#include "metrics.h"

#include <stdio.h>

bool output_start(FILE *stream, const struct config *config);
void output_status(double cycles, size_t queued, uint64_t completed, void *stream);
void output_summary(const struct config *config, const struct summary *summary,
                    uint64_t failures);

#endif
