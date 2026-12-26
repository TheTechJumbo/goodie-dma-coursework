#include "cpu.h"
#include "rng.h"

void cpu_init(struct cpu *cpu, struct bus *bus, int index, uint64_t seed)
{
    int id = bus->queue.dma_count + index;
    *cpu = (struct cpu){
        .bus = bus,
        .fill = {.initiator = id, .kind = REQUEST_FILL},
        .write_back = {.initiator = id, .kind = REQUEST_WRITE_BACK},
        .region_base = (index % MEMORY_SEGMENT_COUNT) * MEMORY_SEGMENT_BYTES +
                       (index / MEMORY_SEGMENT_COUNT) * CPU_LOCAL_REGION_STRIDE_BYTES,
        .random_state = rng_seed(seed, DMA_COUNT_MAX + index),
    };
}

static bool repay(struct cpu *cpu)
{
    uint64_t cycles = cpu->owed;
    cpu->owed = 0;
    return bus_delay(cpu->bus, cycles);
}

static bool replace_line(struct cpu *cpu, unsigned index, uint32_t base)
{
    struct cache_entry *entry = &cpu->cache[index];
    bool dirty = entry->valid && entry->dirty;
    if (dirty) {
        cpu->write_back.address = entry->tag * CACHE_BYTES + index * LINE_BYTES;
        cpu->write_back.line = entry->line;
        if (!bus_submit(cpu->bus, &cpu->write_back)) {
            return false;
        }
    }

    /* Post both before waiting. Every policy grants this CPU's oldest
     * request first, so fill completion also frees its single victim buffer. */
    cpu->fill.address = base;
    if (!bus_submit(cpu->bus, &cpu->fill) || !bus_wait(cpu->bus, &cpu->fill)) {
        return false;
    }
    /* The bus checks each line during the transfer. */
    if (cpu->fill.result != MEMORY_OK || (dirty && cpu->write_back.result != MEMORY_OK)) {
        bus_stop(cpu->bus);
        return false;
    }

    *entry = (struct cache_entry){
        .valid = true, .tag = base / CACHE_BYTES, .line = cpu->fill.line,
    };
    ++cpu->misses;
    cpu->dirty_victims += dirty;
    metrics_access(&cpu->measured, &cpu->bus->metrics.window, cpu->fill.completed_ns,
                   &cpu->fill, dirty ? &cpu->write_back : NULL);
    cpu->owed += FILL_DELIVERY_CYCLES;
    return true;
}

bool cpu_access(struct cpu *cpu, uint32_t address, bool store)
{
    uint32_t base = address - address % LINE_BYTES;
    unsigned index = (address / LINE_BYTES) % CACHE_LINE_COUNT;
    struct cache_entry *entry = &cpu->cache[index];
    cpu->owed += CACHE_LOOKUP_CYCLES;
    if (!entry->valid || entry->tag != address / CACHE_BYTES) {
        if (!repay(cpu) || !replace_line(cpu, index, base)) {
            return false;
        }
    } else {
        /* A private hit happens ahead of wall time by the unpaid cycles. */
        metrics_access(&cpu->measured, &cpu->bus->metrics.window,
                       monotonic_ns() + cpu->owed * CYCLE_NS, NULL, NULL);
    }

    if (store) {
        line_make(&entry->line, base, cpu->fill.initiator, ++cpu->stores);
        entry->dirty = true;
    }
    ++cpu->accesses;
    return cpu->owed <= CPU_OWED_LIMIT || repay(cpu);
}

void *cpu_run(void *arg)
{
    struct cpu *cpu = arg;
    uint64_t *state = &cpu->random_state;
    const unsigned range = CPU_COMPUTE_CYCLES_MAX - CPU_COMPUTE_CYCLES_MIN + 1;
    while (!cpu->bus->stopping) {
        cpu->owed += CPU_COMPUTE_CYCLES_MIN + rng_draw(state, range);
        bool local = rng_draw(state, 100) < CPU_LOCAL_ACCESS_PERCENT;
        unsigned bytes = local ? CPU_LOCAL_REGION_BYTES : MEMORY_BYTES;
        uint32_t address = (local ? cpu->region_base : 0) +
                           WORD_BYTES * rng_draw(state, bytes / WORD_BYTES);
        bool store = rng_draw(state, 100) < CPU_STORE_PERCENT;
        if (!cpu_access(cpu, address, store)) {
            break;
        }
    }
    return NULL;
}
