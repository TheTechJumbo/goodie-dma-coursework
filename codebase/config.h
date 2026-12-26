#ifndef CONFIG_H
#define CONFIG_H

#include <stdbool.h>
#include <stdint.h>

enum arbitration_policy {
    ARBITRATION_FIFO,
    ARBITRATION_PRIORITY,
    ARBITRATION_ROUND_ROBIN,
};

struct config {
    int cpu_count;
    int dma_count;
    int queue_depth;
    enum arbitration_policy policy;
    int timeout_seconds;
    uint64_t seed;
    bool check_only, csv, trace;
};

enum config_result {
    CONFIG_READY,
    CONFIG_HELP,
    CONFIG_INVALID,
};

enum config_result config_parse(int argc, char *argv[], struct config *config);
const char *config_policy_name(enum arbitration_policy policy);

#endif
