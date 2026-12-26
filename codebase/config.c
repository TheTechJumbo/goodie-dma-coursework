#define _POSIX_C_SOURCE 200809L

#include "config.h"
#include "params.h"

#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static const char *const policy_names[] = {
    [ARBITRATION_FIFO] = "fifo",
    [ARBITRATION_PRIORITY] = "priority",
    [ARBITRATION_ROUND_ROBIN] = "rr",
};

const char *config_policy_name(enum arbitration_policy policy)
{
    return policy_names[policy];
}

static void print_usage(const char *program)
{
    printf("Usage: %s [-n CPUs] [-D DMAs] [-q DEPTH] [-p POLICY]\n"
           "       [-t SECONDS] [-S SEED] [-c] [-C] [-v] [-h]\n"
           "  -n CPUs     CPU count (%d-%d, default %d)\n"
           "  -D DMAs     DMA engine count (%d-%d, default %d)\n"
           "  -q DEPTH    Queue depth (%d-%d, default %d)\n"
           "  -p POLICY   fifo, priority or rr (default %s)\n"
           "  -t SECONDS  Timeout (%d-%d, default %d)\n"
           "  -S SEED     Unsigned 64-bit decimal seed (default time of day)\n"
           "  -c          Validate configuration and exit without running\n"
           "  -C          Write the summary as CSV to stdout\n"
           "  -v          Trace requests to stderr (changes run timing)\n"
           "  -h          Show this help\n",
           program, CPU_COUNT_MIN, CPU_COUNT_MAX, CPU_COUNT_DEFAULT,
           DMA_COUNT_MIN, DMA_COUNT_MAX, DMA_COUNT_DEFAULT,
           QUEUE_DEPTH_MIN, QUEUE_DEPTH_MAX, QUEUE_DEPTH_DEFAULT,
           config_policy_name(ARBITRATION_POLICY_DEFAULT),
           TIMEOUT_SECONDS_MIN, TIMEOUT_SECONDS_MAX, TIMEOUT_SECONDS_DEFAULT);
}

static bool parse_unsigned(const char *argument, uintmax_t *value)
{
    if (argument[0] < '0' || argument[0] > '9') {
        return false;
    }

    char *end;
    errno = 0;
    uintmax_t parsed = strtoumax(argument, &end, 10);
    if (errno == ERANGE || *end != '\0') {
        return false;
    }

    *value = parsed;
    return true;
}

static bool parse_range(int option, const char *argument, int minimum,
                        int maximum, int *value)
{
    uintmax_t parsed;
    if (!parse_unsigned(argument, &parsed) || parsed < (uintmax_t)minimum ||
        parsed > (uintmax_t)maximum) {
        fprintf(stderr, "-%c expects an integer from %d to %d, got '%s'.\n",
                option, minimum, maximum, argument);
        return false;
    }

    *value = (int)parsed;
    return true;
}

static bool parse_policy(const char *argument, enum arbitration_policy *policy)
{
    for (size_t index = 0; index < sizeof policy_names / sizeof policy_names[0];
         ++index) {
        if (strcmp(argument, policy_names[index]) == 0) {
            *policy = (enum arbitration_policy)index;
            return true;
        }
    }

    fprintf(stderr, "-p expects fifo, priority or rr, got '%s'.\n", argument);
    return false;
}

enum config_result config_parse(int argc, char *argv[], struct config *config)
{
    *config = (struct config){
        .cpu_count = CPU_COUNT_DEFAULT,
        .dma_count = DMA_COUNT_DEFAULT,
        .queue_depth = QUEUE_DEPTH_DEFAULT,
        .policy = ARBITRATION_POLICY_DEFAULT,
        .timeout_seconds = TIMEOUT_SECONDS_DEFAULT,
    };

    bool seed_given = false;
    bool help_requested = false;
    opterr = 0;

    int option;
    while ((option = getopt(argc, argv, ":n:D:q:p:t:S:cCvh")) != -1) {
        switch (option) {
        case 'n':
            if (!parse_range(option, optarg, CPU_COUNT_MIN, CPU_COUNT_MAX,
                             &config->cpu_count)) {
                return CONFIG_INVALID;
            }
            break;
        case 'D':
            if (!parse_range(option, optarg, DMA_COUNT_MIN, DMA_COUNT_MAX,
                             &config->dma_count)) {
                return CONFIG_INVALID;
            }
            break;
        case 'q':
            if (!parse_range(option, optarg, QUEUE_DEPTH_MIN, QUEUE_DEPTH_MAX,
                             &config->queue_depth)) {
                return CONFIG_INVALID;
            }
            break;
        case 'p':
            if (!parse_policy(optarg, &config->policy)) {
                return CONFIG_INVALID;
            }
            break;
        case 't':
            if (!parse_range(option, optarg, TIMEOUT_SECONDS_MIN,
                             TIMEOUT_SECONDS_MAX, &config->timeout_seconds)) {
                return CONFIG_INVALID;
            }
            break;
        case 'S': {
            uintmax_t seed;
            if (!parse_unsigned(optarg, &seed) || seed > UINT64_MAX) {
                fprintf(stderr, "-S expects a seed from 0 to %" PRIu64
                                ", got '%s'.\n", UINT64_MAX, optarg);
                return CONFIG_INVALID;
            }
            config->seed = (uint64_t)seed;
            seed_given = true;
            break;
        }
        case 'c':
            config->check_only = true;
            break;
        case 'C':
            config->csv = true;
            break;
        case 'v':
            config->trace = true;
            break;
        case 'h':
            help_requested = true;
            break;
        case ':':
            fprintf(stderr, "Option -%c requires a value.\n", optopt);
            return CONFIG_INVALID;
        default:
            fprintf(stderr, "Unknown option: -%c.\n", optopt);
            return CONFIG_INVALID;
        }
    }

    if (optind < argc) {
        fprintf(stderr, "Unexpected argument: '%s'.\n", argv[optind]);
        return CONFIG_INVALID;
    }

    if (help_requested) {
        print_usage(argv[0]);
        return CONFIG_HELP;
    }

    if (!seed_given) {
        time_t now = time(NULL);
        if (now == (time_t)-1) {
            fputs("Cannot read the current time for a default seed.\n", stderr);
            return CONFIG_INVALID;
        }
        config->seed = (uint64_t)now;
    }

    return CONFIG_READY;
}
