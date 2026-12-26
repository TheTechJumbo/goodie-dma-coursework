#define _POSIX_C_SOURCE 200809L

#include "output.h"

#include <inttypes.h>
#include <time.h>
#include <unistd.h>

bool output_start(FILE *stream, const struct config *config)
{
    char host[256], date[64];
    time_t now = time(NULL);
    struct tm local;
    if (now == (time_t)-1 || !localtime_r(&now, &local) ||
        !strftime(date, sizeof date, "%Y-%m-%d %H:%M:%S %z", &local)) {
        fputs("Could not determine the startup date and time.\n", stderr);
        return false;
    }
    if (gethostname(host, sizeof host) != 0) {
        perror("gethostname");
        return false;
    }
    host[sizeof host - 1] = '\0';
    fprintf(stream, "ELE430 candidate=%s host=%s started=%s\n", CANDIDATE_NUMBER, host, date);
    fprintf(stream, "Configuration n=%d D=%d q=%d p=%s t=%d s S=%" PRIu64
            " csv=%s trace=%s\n", config->cpu_count, config->dma_count, config->queue_depth,
            config_policy_name(config->policy), config->timeout_seconds, config->seed,
            config->csv ? "on" : "off", config->trace ? "on" : "off");
    fprintf(stream, "Cycle=%d us warm-up limit=%d cycles bus width=%d bytes wait states=%d/%d\n",
            CYCLE_MICROSECONDS, WARMUP_CYCLES, BUS_WIDTH_BYTES,
            SEGMENT_0_WAIT_STATES, SEGMENT_1_WAIT_STATES);
    fprintf(stream, "Memory=%d bytes in %d segments of %d bytes, cache=%d bytes, "
            "line=%d bytes, word=%d bytes\n", MEMORY_BYTES, MEMORY_SEGMENT_COUNT,
            MEMORY_SEGMENT_BYTES, CACHE_BYTES, LINE_BYTES, WORD_BYTES);
    fprintf(stream, "Cycle costs arbitration=%d address=%d data=%d lookup=%d delivery=%d, "
            "CPU batch limit=%d cycles\n", BUS_ARBITRATION_CYCLES, BUS_ADDRESS_CYCLES,
            BUS_DATA_BEATS, CACHE_LOOKUP_CYCLES, FILL_DELIVERY_CYCLES, CPU_OWED_LIMIT);
    fprintf(stream, "CPU compute=%d–%d cycles stores=%d%% local=%d%% region=%d bytes stride=%d bytes, "
            "DMA idle=%d–%d cycles writes=%d%%\n", CPU_COMPUTE_CYCLES_MIN,
            CPU_COMPUTE_CYCLES_MAX, CPU_STORE_PERCENT, CPU_LOCAL_ACCESS_PERCENT,
            CPU_LOCAL_REGION_BYTES, CPU_LOCAL_REGION_STRIDE_BYTES, DMA_IDLE_CYCLES_MIN,
            DMA_IDLE_CYCLES_MAX, DMA_WRITE_PERCENT);
    return fflush(stream) == 0 && !ferror(stream);
}

void output_status(double cycles, size_t queued, uint64_t completed, void *stream)
{
    fprintf(stream, "Status cycle=%.0f queued=%zu completed=%" PRIu64 "\n",
            cycles, queued, completed);
    fflush(stream);
}

static void heading(const struct config *config, const char *scope)
{
    if (!config->csv) {
        printf("\n%s\n", scope);
    }
}

static void metric(const struct config *config, const char *scope, const char *name, double value)
{
    if (config->csv) {
        printf("%d,%d,%d,%s,%d,%" PRIu64 ",%d,%d,%d,%d,%s,%s,%.15g\n",
               config->cpu_count, config->dma_count, config->queue_depth,
               config_policy_name(config->policy), config->timeout_seconds, config->seed,
               CYCLE_MICROSECONDS, BUS_WIDTH_BYTES, SEGMENT_0_WAIT_STATES,
               SEGMENT_1_WAIT_STATES, scope, name, value);
    } else {
        printf("  %-40s %.8g\n", name, value);
    }
}

static void traffic(const struct config *config, const char *scope,
                    const struct traffic_summary *summary)
{
    metric(config, scope, "completed", summary->completed);
    metric(config, scope, "fills", summary->fills);
    metric(config, scope, "write_backs", summary->write_backs);
    metric(config, scope, "dma_reads", summary->reads);
    metric(config, scope, "dma_writes", summary->writes);
    metric(config, scope, "transactions_per_1000_cycles", summary->per_1000_cycles);
    metric(config, scope, "bus_utilisation_fraction", summary->utilisation);
    metric(config, scope, "mean_nominal_service_cycles", summary->mean_nominal_service);
    metric(config, scope, "mean_queueing_cycles", summary->mean_queueing);
    metric(config, scope, "max_queueing_cycles", summary->max_queueing);
    metric(config, scope, "mean_residence_cycles", summary->mean_residence);
    metric(config, scope, "lifetime_attempted", summary->lifetime.tried);
    metric(config, scope, "lifetime_admitted", summary->lifetime.admitted);
    metric(config, scope, "lifetime_granted", summary->lifetime.granted);
    metric(config, scope, "lifetime_completed", summary->lifetime.completed);
    metric(config, scope, "lifetime_still_queued",
           summary->lifetime.admitted - summary->lifetime.granted);
}

static void latency(const struct config *config, const char *scope,
                    const struct latency_summary *summary)
{
    heading(config, scope);
    metric(config, scope, "samples", summary->samples);
    metric(config, scope, "mean_cycles", summary->mean);
    metric(config, scope, "p95_cycles", summary->p95);
    metric(config, scope, "max_cycles", summary->maximum);
}

static void cache(const struct config *config, const char *scope, const struct cpu_summary *cpu)
{
    metric(config, scope, "accesses", cpu->accesses);
    metric(config, scope, "misses", cpu->misses);
    metric(config, scope, "dirty_victims", cpu->dirty_victims);
    metric(config, scope, "miss_rate", cpu->miss_rate);
    metric(config, scope, "dirty_victim_fraction", cpu->dirty_fraction);
    metric(config, scope, "measured_amat_cycles", cpu->measured_amat);
    metric(config, scope, "formula_amat_cycles", cpu->formula_amat);
}

void output_summary(const struct config *config, const struct summary *summary,
                    uint64_t failures)
{
    if (config->csv) {
        puts("cpu_count,dma_count,queue_depth,policy,timeout_seconds,seed,cycle_us,"
             "bus_width_bytes,segment_0_wait,segment_1_wait,scope,metric,value");
    }
    heading(config, "Overall");
    metric(config, "Overall", "warmup_cycles", summary->warmup_cycles);
    metric(config, "Overall", "measured_cycles", summary->cycles);
    metric(config, "Overall", "integrity_failures", failures);
    metric(config, "Overall", "mean_queue_depth", summary->mean_depth);
    metric(config, "Overall", "max_queue_depth", summary->max_depth);
    metric(config, "Overall", "data_utilisation_fraction", summary->data_utilisation);
    metric(config, "Overall", "bandwidth_bytes_per_cycle", summary->bytes_per_cycle);
    metric(config, "Overall", "peak_bytes_per_cycle", summary->peak_bytes_per_cycle);
    traffic(config, "Overall", &summary->total);
    cache(config, "Overall", &summary->overall);

    for (int i = 0; i < MEMORY_SEGMENT_COUNT; ++i) {
        char scope[24];
        snprintf(scope, sizeof scope, "Segment%d", i);
        heading(config, scope);
        metric(config, scope, "bus_utilisation_fraction", summary->segment_utilisation[i]);
    }
    latency(config, "CPU latency", &summary->cpu_latency);
    latency(config, "DMA latency", &summary->dma_latency);

    for (int d = 0; d < config->dma_count; ++d) {
        char scope[24];
        snprintf(scope, sizeof scope, "DMA%d", d);
        heading(config, scope);
        traffic(config, scope, &summary->initiator[d]);
    }
    for (int c = 0; c < config->cpu_count; ++c) {
        char scope[24];
        snprintf(scope, sizeof scope, "CPU%d", c);
        heading(config, scope);
        traffic(config, scope, &summary->initiator[config->dma_count + c]);
        cache(config, scope, &summary->cpu[c]);
    }
}
