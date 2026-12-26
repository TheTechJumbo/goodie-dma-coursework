#include "../memory.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do {                                              \
    if (!(condition)) {                                                    \
        fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE);                                                \
    }                                                                      \
} while (0)

static void test_decode_and_timing(void)
{
    CHECK(memory_segment(0x0000) == 0);
    CHECK(memory_segment(0x7fff) == 0);
    CHECK(memory_segment(0x8000) == 1);
    CHECK(memory_segment(0xffff) == 1);
    CHECK(memory_segment(0x10000) == -1);
    CHECK(memory_segment(UINT32_MAX) == -1);

    /* One arbitration and one address cycle, then waits and data beats. */
    unsigned beats = BUS_WIDTH_BYTES == 4 ? 16 : BUS_WIDTH_BYTES == 8 ? 8 : 4;
    CHECK(bus_service_cycles(0x7fc0) == 2 + SEGMENT_0_WAIT_STATES + beats);
    CHECK(bus_service_cycles(0x8000) == 2 + SEGMENT_1_WAIT_STATES + beats);
    CHECK(bus_service_cycles(0x10000) == 0);
}

static void test_transfers(void)
{
    struct memory memory;
    struct memory_line line, read_back;
    memory_init(&memory);
    for (uint32_t address = 0; address < MEMORY_BYTES; address += LINE_BYTES) {
        CHECK(memory_read(&memory, address, &line) == MEMORY_OK);
        CHECK(line.writer == INITIAL_WRITER && line.sequence == 0);
        CHECK(line_valid(&line, address));
    }

    /* Cover both ends of each segment and equal offsets in different ones. */
    const uint32_t bases[] = {0, 0x7fc0, 0x8000, 0xffc0};
    for (size_t i = 0; i < sizeof bases / sizeof bases[0]; ++i) {
        line_make(&line, bases[i], 2, i + 1);
        CHECK(memory_write(&memory, bases[i], &line) == MEMORY_OK);
        line.payload[0] ^= 1; /* A write must store its own copy. */
    }
    for (size_t i = 0; i < sizeof bases / sizeof bases[0]; ++i) {
        CHECK(memory_read(&memory, bases[i], &read_back) == MEMORY_OK);
        line_make(&line, bases[i], 2, i + 1);
        CHECK(memcmp(&line, &read_back, sizeof line) == 0);
    }

    line_make(&line, 0, 1, UINT64_MAX);
    CHECK(memory_write(&memory, 0, &line) == MEMORY_OK);
    CHECK(memory_write(&memory, 1, &line) == MEMORY_BAD_ADDRESS);
    CHECK(memory_write(&memory, 0x10000, &line) == MEMORY_BAD_ADDRESS);
    CHECK(memory_read(&memory, 0xffff, &read_back) == MEMORY_BAD_ADDRESS);
    CHECK(memory_read(&memory, UINT32_MAX, &read_back) == MEMORY_BAD_ADDRESS);
    CHECK(memory_read(&memory, 0, &read_back) == MEMORY_OK);
    CHECK(memcmp(&line, &read_back, sizeof line) == 0);
}

static void test_integrity(void)
{
    struct memory memory;
    struct memory_line older, newer, torn, read_back;
    memory_init(&memory);
    line_make(&older, 0, 1, 7);
    line_make(&newer, 0, 1, 8);
    CHECK(memory_write(&memory, 0, &newer) == MEMORY_OK);
    CHECK(line_valid(&older, 0)); /* Stale data is allowed. */
    CHECK(!line_valid(&newer, 0x8000));
    CHECK(memory_write(&memory, 0x8000, &newer) == MEMORY_CORRUPT);

    torn = newer;
    memcpy(&torn, &older, LINE_BYTES / 2);
    CHECK(!line_valid(&torn, 0));
    CHECK(memory_write(&memory, 0, &torn) == MEMORY_CORRUPT);
    CHECK(memory_read(&memory, 0, &read_back) == MEMORY_OK);
    CHECK(memcmp(&newer, &read_back, sizeof newer) == 0);

    /* Inject faults directly to exercise the checks on the read path. */
    memory.segments[0][0] = torn;
    memory.segments[1][0] = newer;
    CHECK(memory_read(&memory, 0, &read_back) == MEMORY_CORRUPT);
    CHECK(memory_read(&memory, 0x8000, &read_back) == MEMORY_CORRUPT);

    /* A changed header or payload byte must invalidate the pattern. */
    for (size_t i = 0; i < sizeof newer; ++i) {
        struct memory_line damaged = newer;
        ((unsigned char *)&damaged)[i] ^= 1;
        CHECK(!line_valid(&damaged, 0));
    }
    newer.address = 0x8000;
    CHECK(!line_valid(&newer, 0x8000));
}

int main(void)
{
    test_decode_and_timing();
    test_transfers();
    test_integrity();
    printf("Memory tests passed (width %d, waits %d/%d).\n",
           BUS_WIDTH_BYTES, SEGMENT_0_WAIT_STATES, SEGMENT_1_WAIT_STATES);
    return EXIT_SUCCESS;
}
