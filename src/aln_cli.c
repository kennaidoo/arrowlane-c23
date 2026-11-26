#include "aln.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *lane_name(enum aln_lane lane) {
    switch (lane) {
        case ALN_LANE_JSON:
            return "json";
        case ALN_LANE_IPC:
            return "ipc";
        case ALN_LANE_IPC_ZSTD:
            return "ipc-zstd";
        case ALN_LANE_SHM:
            return "shm";
    }
    return "unknown";
}

static double round4(double value) {
    return (double)(long long)(value * 10000.0 + 0.5) / 10000.0;
}

static int usage(void) {
    fprintf(stderr,
            "usage: aln select --rows N --bytes N [--topology T] [--policy P]\n"
            "                  [--allow a,b] [--shm-ready] [--json]\n");
    return 2;
}

static bool parse_topology(const char *text, enum aln_topology *out) {
    if (strcmp(text, "same_host") == 0) {
        *out = ALN_TOPO_SAME_HOST;
        return true;
    }
    if (strcmp(text, "same_network") == 0) {
        *out = ALN_TOPO_SAME_NETWORK;
        return true;
    }
    if (strcmp(text, "wide_area") == 0) {
        *out = ALN_TOPO_WIDE_AREA;
        return true;
    }
    return false;
}

static bool parse_policy(const char *text, enum aln_policy *out) {
    if (strcmp(text, "latency") == 0) {
        *out = ALN_POLICY_LATENCY;
        return true;
    }
    if (strcmp(text, "throughput") == 0) {
        *out = ALN_POLICY_THROUGHPUT;
        return true;
    }
    if (strcmp(text, "cpu") == 0) {
        *out = ALN_POLICY_CPU;
        return true;
    }
    return false;
}

static size_t split_allowed(char *text, const char **names, size_t cap) {
    size_t count = 0;
    char *cursor = text;
    while (cursor != nullptr && *cursor != '\0' && count < cap) {
        char *comma = strchr(cursor, ',');
        if (comma != nullptr) {
            *comma = '\0';
        }
        while (*cursor == ' ' || *cursor == '\t') {
            ++cursor;
        }
        char *end = cursor + strlen(cursor);
        while (end > cursor && (end[-1] == ' ' || end[-1] == '\t')) {
            *--end = '\0';
        }
        if (*cursor != '\0') {
            names[count++] = cursor;
        }
        cursor = comma == nullptr ? nullptr : comma + 1;
    }
    return count;
}

static int select_command(int argc, char **argv) {
    uint64_t rows = 0;
    uint64_t bytes = 0;
    bool have_rows = false;
    bool have_bytes = false;
    bool shm_ready = false;
    bool as_json = false;
    const char *topology_text = nullptr;
    const char *policy_text = nullptr;
    const char *allow_text = nullptr;
    for (int index = 0; index < argc; ++index) {
        const char *flag = argv[index];
        if (strcmp(flag, "--rows") == 0) {
            if (++index >= argc) {
                return usage();
            }
            rows = strtoull(argv[index], nullptr, 10);
            have_rows = true;
        } else if (strcmp(flag, "--bytes") == 0) {
            if (++index >= argc) {
                return usage();
            }
            bytes = strtoull(argv[index], nullptr, 10);
            have_bytes = true;
        } else if (strcmp(flag, "--topology") == 0) {
            if (++index >= argc) {
                return usage();
            }
            topology_text = argv[index];
        } else if (strcmp(flag, "--policy") == 0) {
            if (++index >= argc) {
                return usage();
            }
            policy_text = argv[index];
        } else if (strcmp(flag, "--allow") == 0) {
            if (++index >= argc) {
                return usage();
            }
            allow_text = argv[index];
        } else if (strcmp(flag, "--model") == 0) {
            if (++index >= argc) {
                return usage();
            }
            /* The cost model is compiled in; the flag keeps CLI parity. */
        } else if (strcmp(flag, "--shm-ready") == 0) {
            shm_ready = true;
        } else if (strcmp(flag, "--json") == 0) {
            as_json = true;
        } else {
            return usage();
        }
    }
    if (!have_rows || !have_bytes) {
        return usage();
    }
    enum aln_topology topology = ALN_TOPO_SAME_NETWORK;
    if (topology_text != nullptr && !parse_topology(topology_text, &topology)) {
        fprintf(stderr, "error: Config: unknown topology %s\n", topology_text);
        return 2;
    }
    enum aln_policy policy = ALN_POLICY_LATENCY;
    if (policy_text != nullptr && !parse_policy(policy_text, &policy)) {
        fprintf(stderr, "error: Config: unknown policy %s\n", policy_text);
        return 2;
    }
    char allow_buffer[256];
    const char *allowed[8] = {0};
    if (allow_text != nullptr) {
        snprintf(allow_buffer, sizeof allow_buffer, "%s", allow_text);
        split_allowed(allow_buffer, allowed, 8);
    }
    struct aln_decision decision;
    const enum aln_status status =
        aln_select(rows, bytes, topology, policy, allow_text != nullptr ? allowed : nullptr,
                   shm_ready, &decision);
    if (status != ALN_OK) {
        fprintf(stderr, "error: %s\n", aln_status_text(status));
        return 1;
    }
    if (!as_json) {
        printf("lane=%s reason=%s predicted_ms=%.3f predicted_bytes=%" PRIu64 "\n",
               lane_name(decision.lane), decision.reason, decision.predicted_ms,
               decision.predicted_bytes);
        return 0;
    }
    printf("{\"lane\":\"%s\",\"reason\":\"%s\",\"predicted_ms\":%.4f,\"predicted_bytes\":%" PRIu64
           ",\"scores\":[",
           lane_name(decision.lane), decision.reason, round4(decision.predicted_ms),
           decision.predicted_bytes);
    for (size_t index = 0; index < decision.score_count; ++index) {
        if (index != 0) {
            putchar(',');
        }
        printf("[\"%s\",%.4f]", decision.scores[index].name,
               round4(decision.scores[index].value));
    }
    printf("],\"rejected\":[");
    for (size_t index = 0; index < decision.reject_count; ++index) {
        if (index != 0) {
            putchar(',');
        }
        printf("[\"%s\",\"%s\"]", decision.rejected[index].name, decision.rejected[index].why);
    }
    printf("]}\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "--version") == 0) {
        printf("%s\n", ALN_PRODUCER);
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "select") == 0) {
        return select_command(argc - 2, argv + 2);
    }
    return usage();
}
