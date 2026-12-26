#include "../cpu.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do {                                              \
    if (!(condition)) {                                                    \
        fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE);                                                \
    }                                                                      \
} while (0)

/* A synchronous stand-in for the bus lets us check private cache behaviour
 * and the exact cycles paid before each submission without wall-clock sleeps. */
static uint64_t paid;

bool bus_delay(struct bus *bus, uint64_t cycles)
{
    CHECK(queue_empty(&bus->queue));
    paid += cycles;
    return true;
}

bool bus_submit(struct bus *bus, struct request *request)
{
    return queue_try_enqueue(&bus->queue, request);
}

bool bus_wait(struct bus *bus, struct request *fill)
{
    CHECK(fill->kind == REQUEST_FILL);
    struct request *first = queue_grant(&bus->queue);
    if (first != fill) {
        CHECK(first && first->kind == REQUEST_WRITE_BACK);
        first->result = memory_write(&bus->memory, first->address, &first->line);
        CHECK(queue_grant(&bus->queue) == fill);
    }
    fill->result = memory_read(&bus->memory, fill->address, &fill->line);
    return true;
}

void bus_stop(struct bus *bus)
{
    bus->stopping = true;
}

int main(void)
{
    struct bus bus = {0};
    struct config config = {
        .cpu_count = CPU_COUNT_MAX, .dma_count = 2,
        .queue_depth = 2, .policy = ARBITRATION_PRIORITY,
    };
    CHECK(queue_init(&bus.queue, &config));
    memory_init(&bus.memory);

    struct cpu cpu;
    const unsigned bases[] = {0, 0x8000, 0x1000, 0x9000, 0x2000, 0xa000, 0x3000, 0xb000};
    for (int i = 0; i < CPU_COUNT_MAX; ++i) {
        cpu_init(&cpu, &bus, i, 0);
        CHECK(cpu.region_base == bases[i]);
        CHECK(cpu.fill.initiator == 2 + i && cpu.write_back.initiator == 2 + i);
    }

    /* Different words of one line share a single cold fill. */
    struct cache_entry *entry = &cpu.cache[41];
    cpu.owed = 3;
    CHECK(cpu_access(&cpu, 0x0a74, false));
    CHECK(entry->valid && entry->tag == 0 && !entry->dirty);
    CHECK(line_valid(&entry->line, 0x0a40));
    CHECK(paid == 3 + CACHE_LOOKUP_CYCLES && cpu.owed == FILL_DELIVERY_CYCLES);
    CHECK(cpu_access(&cpu, 0x0a40, false));
    CHECK(cpu.misses == 1 && bus.queue.next_sequence == 2);
    CHECK(cpu.owed == FILL_DELIVERY_CYCLES + CACHE_LOOKUP_CYCLES);

    /* A store miss replaces a clean line and allocates a dirty one.
     * A subsequent store hit changes the pattern without touching memory. */
    CHECK(cpu_access(&cpu, 0x3a44, true));
    CHECK(paid == 3 + 3 * CACHE_LOOKUP_CYCLES + FILL_DELIVERY_CYCLES);
    CHECK(entry->tag == 3 && entry->dirty && entry->line.sequence == 1);
    CHECK(cpu_access(&cpu, 0x3a7c, true));
    CHECK(entry->line.writer == 9 && entry->line.sequence == 2);
    CHECK(cpu.dirty_victims == 0 && bus.queue.next_sequence == 3);
    struct memory_line copy;
    CHECK(memory_read(&bus.memory, 0x3a40, &copy) == MEMORY_OK);
    CHECK(copy.writer == INITIAL_WRITER);

    /* The Appendix C.3 conflict must write the old tag, then fill the new. */
    CHECK(cpu_access(&cpu, 0x9a74, false));
    CHECK(cpu.write_back.address == 0x3a40 && cpu.fill.address == 0x9a40);
    CHECK(cpu.write_back.sequence == 3 && cpu.fill.sequence == 4);
    CHECK(memory_read(&bus.memory, 0x3a40, &copy) == MEMORY_OK);
    CHECK(copy.writer == 9 && copy.sequence == 2);
    CHECK(entry->tag == 9 && !entry->dirty && line_valid(&entry->line, 0x9a40));
    CHECK(cpu.accesses == 5 && cpu.misses == 3 && cpu.dirty_victims == 1);

    cpu.owed = CPU_OWED_LIMIT;
    CHECK(cpu_access(&cpu, 0x9a40, false));
    CHECK(cpu.owed == 0 && bus.queue.next_sequence == 5);
    CHECK(cpu_access(&cpu, 0x3a40, false));
    CHECK(entry->line.writer == 9 && entry->line.sequence == 2);
    CHECK(!bus.stopping);

    puts("CPU cache hits, misses, dirty eviction and cycle tests passed.");
    return EXIT_SUCCESS;
}
