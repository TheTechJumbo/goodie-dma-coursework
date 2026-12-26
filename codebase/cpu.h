#ifndef CPU_H
#define CPU_H

#include "bus.h"

struct cache_entry {
    bool valid, dirty;
    uint32_t tag;
    struct memory_line line;
};

/* Private to one CPU until joined, except for submitted requests which
 * follow the ownership rules in bus.h. Main owns the storage throughout. */
struct cpu {
    struct bus *bus;
    struct request fill, write_back;
    struct cache_entry cache[CACHE_LINE_COUNT];
    uint32_t region_base;
    uint64_t random_state, owed;
    uint64_t accesses, misses, dirty_victims, stores;
    struct cpu_metrics measured;
};

void cpu_init(struct cpu *cpu, struct bus *bus, int index, uint64_t seed);
/* One aligned word access, excluding compute cycles. False ends the loop. */
bool cpu_access(struct cpu *cpu, uint32_t address, bool store);
void *cpu_run(void *arg);

#endif
