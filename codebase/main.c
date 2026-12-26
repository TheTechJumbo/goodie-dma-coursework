#define _POSIX_C_SOURCE 200809L

#include "config.h"
#include "cpu.h"
#include "dma.h"
#include "output.h"
#include "rng.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void join_thread(pthread_t thread)
{
    int rc = pthread_join(thread, NULL);
    if (rc != 0) {
        fprintf(stderr, "pthread_join: %s\n", strerror(rc));
        exit(EXIT_FAILURE);
    }
}

static int simulate(const struct config *config)
{
    struct bus bus;
    if (!bus_init(&bus, config)) {
        return EXIT_FAILURE;
    }

    struct dma dmas[DMA_COUNT_MAX];
    struct cpu cpus[CPU_COUNT_MAX];
    pthread_t arbiter, workers[DMA_COUNT_MAX + CPU_COUNT_MAX];
    int rc = pthread_create(&arbiter, NULL, bus_run, &bus);
    if (rc != 0) {
        fprintf(stderr, "pthread_create (bus): %s\n", strerror(rc));
        bus_destroy(&bus);
        return EXIT_FAILURE;
    }

    int started = 0;
    for (int d = 0; d < config->dma_count; ++d) {
        dmas[d] = (struct dma){
            .bus = &bus, .request = {.initiator = d},
            .random_state = rng_seed(config->seed, d),
        };
        rc = pthread_create(&workers[started], NULL, dma_run, &dmas[d]);
        if (rc != 0) {
            fprintf(stderr, "pthread_create (DMA%d): %s\n", d, strerror(rc));
            goto cleanup;
        }
        ++started;
    }
    for (int c = 0; c < config->cpu_count; ++c) {
        cpu_init(&cpus[c], &bus, c, config->seed);
        rc = pthread_create(&workers[started], NULL, cpu_run, &cpus[c]);
        if (rc != 0) {
            fprintf(stderr, "pthread_create (CPU%d): %s\n", c, strerror(rc));
            goto cleanup;
        }
        ++started;
    }
    bus_wait_timeout(&bus, config->timeout_seconds, output_status,
                     config->csv ? stderr : stdout);

cleanup:
    if (rc != 0) {
        bus_stop(&bus);
    }
    join_thread(arbiter);
    for (int i = 0; i < started; ++i) {
        join_thread(workers[i]);
    }
    if (bus.metrics_failed) {
        fputs("Could not allocate latency samples.\n", stderr);
        rc = EXIT_FAILURE;
    }
    if (!bus_accounted(&bus)) {
        fputs("Inconsistent request counts after shutdown.\n", stderr);
        rc = EXIT_FAILURE;
    }
    if (rc != 0) {
        bus_destroy(&bus);
        return EXIT_FAILURE;
    }

    struct cpu_metrics measured[CPU_COUNT_MAX];
    for (int c = 0; c < config->cpu_count; ++c) {
        measured[c] = cpus[c].measured;
    }
    struct summary summary;
    metrics_summarize(&bus.metrics, measured, config->cpu_count, &summary);
    bus_destroy(&bus);
    output_summary(config, &summary, bus.failures);
    int stdout_result = fflush(stdout);
    int stderr_result = fflush(stderr);
    if (stdout_result == EOF || stderr_result == EOF || ferror(stdout) || ferror(stderr)) {
        fputs("Could not write simulator output.\n", stderr);
        return EXIT_FAILURE;
    }
    return bus.failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

int main(int argc, char *argv[])
{
    struct config config;
    enum config_result result = config_parse(argc, argv, &config);
    if (result == CONFIG_INVALID) {
        fprintf(stderr, "Run %s -h for usage.\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (result == CONFIG_HELP) {
        return EXIT_SUCCESS;
    }

    if (config.check_only) {
        printf("Configuration validated: n=%d D=%d q=%d p=%s t=%d S=%" PRIu64 "\n",
               config.cpu_count, config.dma_count, config.queue_depth,
               config_policy_name(config.policy), config.timeout_seconds, config.seed);
        return fflush(stdout) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
    }
    if (!output_start(config.csv ? stderr : stdout, &config)) {
        fputs("Could not write simulator startup information.\n", stderr);
        return EXIT_FAILURE;
    }
    return simulate(&config);
}
