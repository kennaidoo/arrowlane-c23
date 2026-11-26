#include "aln.h"

#include <string.h>

struct select_entry {
    const char *name;
    enum aln_lane lane;
    double fixed_ms;
    double enc_ms_per_mb;
    double dec_ms_per_mb;
    double ratio;
};

static const struct select_entry kModel[4] = {
    {"ipc", ALN_LANE_IPC, 0.06, 0.301326, 0.002203, 1.000034},
    {"ipc-zstd", ALN_LANE_IPC_ZSTD, 8.094584, 2.249972, 1.280676, 0.311601},
    {"json", ALN_LANE_JSON, 0.002, 197.329541, 152.264359, 2.615945},
    {"shm", ALN_LANE_SHM, 0.05, 0.05, 0.05, 0.0},
};

static const double kWireUsPerMb[3] = {333.0, 800.0, 25000.0};

static int find_name(const char *name) {
    for (int index = 0; index < 4; ++index) {
        if (strcmp(name, kModel[index].name) == 0) {
            return index;
        }
    }
    return -1;
}

static double predict(const struct select_entry *entry, double mb, enum aln_topology topology,
                      enum aln_policy policy) {
    double total = entry->fixed_ms + (entry->enc_ms_per_mb + entry->dec_ms_per_mb) * mb;
    if (policy != ALN_POLICY_CPU) {
        total += (kWireUsPerMb[topology] / 1000.0) * mb * entry->ratio;
    }
    return total;
}

static uint64_t bytes_for(const struct select_entry *entry, uint64_t arrow_bytes) {
    return (uint64_t)((double)arrow_bytes * entry->ratio);
}

static int tie_order(const char *name) {
    if (strcmp(name, "shm") == 0) return 0;
    if (strcmp(name, "ipc-zstd") == 0) return 1;
    if (strcmp(name, "ipc") == 0) return 2;
    if (strcmp(name, "json") == 0) return 3;
    return 99;
}

uint32_t aln_costmodel_sha256_prefix(void) {
    return 0x334f1b55u;
}

double aln_predict_ms(enum aln_lane lane, uint64_t arrow_bytes, enum aln_topology topology,
                      enum aln_policy policy) {
    if (topology > ALN_TOPO_WIDE_AREA || policy > ALN_POLICY_CPU) {
        return 0.0;
    }
    int found = -1;
    for (int index = 0; index < 4; ++index) {
        if (kModel[index].lane == lane) {
            found = index;
            break;
        }
    }
    if (found < 0) {
        return 0.0;
    }
    const double mb = (double)(arrow_bytes > 0 ? arrow_bytes : 1u) / 1e6;
    return predict(&kModel[found], mb, topology, policy);
}

enum aln_status aln_select(uint64_t rows, uint64_t arrow_bytes, enum aln_topology topology,
                           enum aln_policy policy, const char *const *allowed, bool shm_ready,
                           struct aln_decision *out) {
    if (out == nullptr || topology > ALN_TOPO_WIDE_AREA || policy > ALN_POLICY_CPU) {
        return ALN_ERR_INVALID;
    }
    memset(out, 0, sizeof *out);
    if (rows > 0 && arrow_bytes == 0) {
        return ALN_ERR_INVALID;
    }
    const double mb = (double)(arrow_bytes > 0 ? arrow_bytes : 1u) / 1e6;
    const double baseline = predict(&kModel[2], mb, topology, policy);
    if (rows == 0) {
        out->lane = ALN_LANE_JSON;
        out->reason = "EMPTY";
        out->predicted_ms = baseline;
        out->predicted_bytes = arrow_bytes;
        return ALN_OK;
    }

    struct aln_score scores[4];
    struct aln_reject rejected[4];
    size_t score_count = 0;
    size_t reject_count = 0;
    if (allowed == nullptr) {
        for (size_t index = 0; index < 4; ++index) {
            if (kModel[index].lane == ALN_LANE_SHM && !shm_ready) {
                rejected[reject_count++] =
                    (struct aln_reject){kModel[index].name, "SHM_UNAVAILABLE"};
                continue;
            }
            scores[score_count++] = (struct aln_score){
                kModel[index].name, predict(&kModel[index], mb, topology, policy)};
        }
    } else {
        for (size_t index = 0; allowed[index] != nullptr && index < 4u; ++index) {
            const int found = find_name(allowed[index]);
            if (found < 0) {
                rejected[reject_count++] =
                    (struct aln_reject){allowed[index], "UNKNOWN_LANE"};
                continue;
            }
            if (kModel[found].lane == ALN_LANE_SHM && !shm_ready) {
                rejected[reject_count++] =
                    (struct aln_reject){kModel[found].name, "SHM_UNAVAILABLE"};
                continue;
            }
            scores[score_count++] = (struct aln_score){
                kModel[found].name, predict(&kModel[found], mb, topology, policy)};
        }
    }

    if (score_count == 0) {
        out->lane = ALN_LANE_JSON;
        out->reason = "NO_CANDIDATE";
        out->predicted_ms = baseline;
        out->predicted_bytes = arrow_bytes;
        memcpy(out->rejected, rejected, reject_count * sizeof *rejected);
        out->reject_count = reject_count;
        return ALN_OK;
    }

    size_t best = 0;
    if (policy == ALN_POLICY_THROUGHPUT) {
        double lowest = scores[0].value;
        for (size_t index = 1; index < score_count; ++index) {
            if (scores[index].value < lowest) {
                lowest = scores[index].value;
            }
        }
        const double floor = lowest * 1.05;
        bool have = false;
        uint64_t best_bytes = 0;
        for (size_t index = 0; index < score_count; ++index) {
            if (scores[index].value > floor) {
                continue;
            }
            const uint64_t bytes =
                bytes_for(&kModel[find_name(scores[index].name)], arrow_bytes);
            if (!have || bytes < best_bytes ||
                (bytes == best_bytes && scores[index].value < scores[best].value)) {
                best = index;
                best_bytes = bytes;
                have = true;
            }
        }
    } else {
        for (size_t index = 1; index < score_count; ++index) {
            if (scores[index].value < scores[best].value ||
                (scores[index].value == scores[best].value &&
                 tie_order(scores[index].name) < tie_order(scores[best].name))) {
                best = index;
            }
        }
    }

    bool has_json = false;
    for (size_t index = 0; index < score_count; ++index) {
        if (strcmp(scores[index].name, "json") == 0) {
            has_json = true;
        }
    }
    bool too_small = false;
    if (strcmp(scores[best].name, "json") != 0 && has_json) {
        if (policy == ALN_POLICY_THROUGHPUT) {
            const uint64_t chosen =
                bytes_for(&kModel[find_name(scores[best].name)], arrow_bytes);
            const uint64_t base = bytes_for(&kModel[find_name("json")], arrow_bytes);
            too_small = (double)chosen > (double)base * 0.9;
        } else {
            too_small = scores[best].value > baseline * 0.9;
        }
    }

    memcpy(out->scores, scores, score_count * sizeof *scores);
    out->score_count = score_count;
    memcpy(out->rejected, rejected, reject_count * sizeof *rejected);
    out->reject_count = reject_count;
    if (too_small) {
        out->lane = ALN_LANE_JSON;
        out->reason = "GAIN_TOO_SMALL";
        out->predicted_ms = baseline;
        out->predicted_bytes = arrow_bytes;
        return ALN_OK;
    }
    const struct select_entry *winner = &kModel[find_name(scores[best].name)];
    out->lane = winner->lane;
    out->reason = "BEST";
    out->predicted_ms = scores[best].value;
    out->predicted_bytes = bytes_for(winner, arrow_bytes);
    return ALN_OK;
}
