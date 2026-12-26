#include "memory.h"

#include <stddef.h>

_Static_assert(sizeof(struct memory_line) == LINE_BYTES, "Incorrect line size");
_Static_assert(MEMORY_SEGMENT_BYTES % LINE_BYTES == 0, "Line spans segments");

int memory_segment(uint32_t address)
{
    if (address >= MEMORY_BYTES) {
        return -1;
    }
    return (int)(address / MEMORY_SEGMENT_BYTES);
}

uint64_t bus_service_cycles(uint32_t address)
{
    static const uint64_t waits[] = {SEGMENT_0_WAIT_STATES, SEGMENT_1_WAIT_STATES};
    int segment = memory_segment(address);
    if (segment < 0) {
        return 0;
    }
    return BUS_ARBITRATION_CYCLES + BUS_ADDRESS_CYCLES + waits[segment] +
           BUS_DATA_BEATS;
}

/* Mix all four header words with a different odd multiplier at each position.
 * Unsigned wraparound is intentional. No global history is needed to validate
 * a line, so an older but consistent copy can still pass. */
static uint32_t payload_word(const struct memory_line *line, size_t index)
{
    uint32_t factor = 2654435761u + 2u * (uint32_t)index;
    uint32_t word = line->address * factor + line->writer;
    word = word * factor + (uint32_t)(line->sequence >> 32);
    word = word * factor + (uint32_t)line->sequence;
    return word ^ factor;
}

void line_make(struct memory_line *line, uint32_t address, uint32_t writer,
               uint64_t sequence)
{
    line->address = address;
    line->writer = writer;
    line->sequence = sequence;
    for (size_t i = 0; i < sizeof line->payload / sizeof line->payload[0]; ++i) {
        line->payload[i] = payload_word(line, i);
    }
}

bool line_valid(const struct memory_line *line, uint32_t expected_address)
{
    if (line->address != expected_address || expected_address >= MEMORY_BYTES ||
        expected_address % LINE_BYTES != 0) {
        return false;
    }
    for (size_t i = 0; i < sizeof line->payload / sizeof line->payload[0]; ++i) {
        if (line->payload[i] != payload_word(line, i)) {
            return false;
        }
    }
    return true;
}

static size_t line_index(uint32_t address)
{
    return (address % MEMORY_SEGMENT_BYTES) / LINE_BYTES;
}

void memory_init(struct memory *memory)
{
    for (uint32_t address = 0; address < MEMORY_BYTES; address += LINE_BYTES) {
        int segment = memory_segment(address);
        line_make(&memory->segments[segment][line_index(address)], address,
                  INITIAL_WRITER, 0);
    }
}

enum memory_result memory_read(const struct memory *memory, uint32_t address,
                               struct memory_line *line)
{
    int segment = memory_segment(address);
    if (segment < 0 || address % LINE_BYTES != 0) {
        return MEMORY_BAD_ADDRESS;
    }
    *line = memory->segments[segment][line_index(address)];
    return line_valid(line, address) ? MEMORY_OK : MEMORY_CORRUPT;
}

enum memory_result memory_write(struct memory *memory, uint32_t address,
                                const struct memory_line *line)
{
    int segment = memory_segment(address);
    if (segment < 0 || address % LINE_BYTES != 0) {
        return MEMORY_BAD_ADDRESS;
    }
    if (!line_valid(line, address)) {
        return MEMORY_CORRUPT;
    }
    memory->segments[segment][line_index(address)] = *line;
    return MEMORY_OK;
}
