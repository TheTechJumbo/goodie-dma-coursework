#ifndef MEMORY_H
#define MEMORY_H

#include "params.h"

#include <stdbool.h>
#include <stdint.h>

#define INITIAL_WRITER UINT32_MAX

struct memory_line {
    uint32_t address;
    uint32_t writer; /* Initiator ID, or INITIAL_WRITER before the first store. */
    uint64_t sequence; /* Per-writer store number, independent of queue order. */
    uint32_t payload[LINE_BYTES / WORD_BYTES - 4];
};

/* After initialisation only the non-split bus accesses these arrays. */
struct memory {
    struct memory_line segments[MEMORY_SEGMENT_COUNT][MEMORY_SEGMENT_BYTES / LINE_BYTES];
};

enum memory_result {
    MEMORY_OK,
    MEMORY_BAD_ADDRESS,
    MEMORY_CORRUPT,
};

/* Decode any byte address. Out of range returns -1 or zero cycles. */
int memory_segment(uint32_t address);
uint64_t bus_service_cycles(uint32_t address);

void line_make(struct memory_line *line, uint32_t address, uint32_t writer,
               uint64_t sequence);
bool line_valid(const struct memory_line *line, uint32_t expected_address);

void memory_init(struct memory *memory);
/* Transfers take a line base address. Reads return and check the actual data.
 * Failed writes leave memory untouched. */
enum memory_result memory_read(const struct memory *memory, uint32_t address,
                               struct memory_line *line);
enum memory_result memory_write(struct memory *memory, uint32_t address,
                                const struct memory_line *line);

#endif
