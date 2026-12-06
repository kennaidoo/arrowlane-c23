#include "aln.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>

#define CLI_VERSION "arrowlane-c23 0.1.0"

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

static bool parse_lane(const char *text, enum aln_lane *out) {
    if (strcmp(text, "json") == 0) {
        *out = ALN_LANE_JSON;
        return true;
    }
    if (strcmp(text, "ipc") == 0) {
        *out = ALN_LANE_IPC;
        return true;
    }
    if (strcmp(text, "ipc-zstd") == 0) {
        *out = ALN_LANE_IPC_ZSTD;
        return true;
    }
    if (strcmp(text, "shm") == 0) {
        *out = ALN_LANE_SHM;
        return true;
    }
    return false;
}

static double round4(double value) {
    return (double)(long long)(value * 10000.0 + 0.5) / 10000.0;
}

static long peak_rss_kb(void) {
    struct rusage usage = {0};
    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        return 0;
    }
    return (long)usage.ru_maxrss;
}

static int usage(void) {
    fprintf(stderr,
            "usage: aln --version\n"
            "       aln select --rows N --bytes N [--topology T] [--policy P]\n"
            "                  [--allow a,b] [--shm-ready] [--json]\n"
            "       aln pack --lane L --rows N --out FILE [--chunks]\n"
            "                [--rows-per-chunk N]\n"
            "       aln unpack FILE [--json]\n"
            "       aln payload FILE\n"
            "       aln payload-frame --lane L --rows N --out FILE\n"
            "       aln bench --rows N --repeats N [--json]\n"
            "       aln fuzz [--iterations N]\n"
            "       aln shm-roundtrip [--rows N]\n"
            "       aln debug-schema fixture|read FILE\n"
            "       aln describe\n");
    return 2;
}

static bool load_file(const char *path, struct aln_buf *out) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) {
        return false;
    }
    unsigned char chunk[8192];
    size_t got = 0;
    bool ok = true;
    while ((got = fread(chunk, 1, sizeof chunk, file)) > 0) {
        if (aln_buf_append(out, chunk, got) != ALN_OK) {
            ok = false;
            break;
        }
    }
    if (ferror(file) != 0) {
        ok = false;
    }
    fclose(file);
    return ok;
}

static bool save_file(const char *path, const uint8_t *data, size_t len) {
    FILE *file = fopen(path, "wb");
    if (file == nullptr) {
        return false;
    }
    const bool ok = fwrite(data, 1, len, file) == len;
    fclose(file);
    return ok;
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

static int pack_command(int argc, char **argv) {
    enum aln_lane lane = ALN_LANE_JSON;
    long rows = 3;
    long rows_per_chunk = 50'000;
    bool chunks = false;
    const char *out_path = nullptr;
    for (int index = 0; index < argc; ++index) {
        if (strcmp(argv[index], "--lane") == 0) {
            if (++index >= argc || !parse_lane(argv[index], &lane)) {
                return usage();
            }
        } else if (strcmp(argv[index], "--rows") == 0) {
            if (++index >= argc) {
                return usage();
            }
            rows = strtol(argv[index], nullptr, 10);
        } else if (strcmp(argv[index], "--out") == 0) {
            if (++index >= argc) {
                return usage();
            }
            out_path = argv[index];
        } else if (strcmp(argv[index], "--chunks") == 0) {
            chunks = true;
        } else if (strcmp(argv[index], "--rows-per-chunk") == 0) {
            if (++index >= argc) {
                return usage();
            }
            rows_per_chunk = strtol(argv[index], nullptr, 10);
        } else if (strcmp(argv[index], "--token") == 0) {
            if (++index >= argc) {
                return usage();
            }
            /* The shm token is generated for now; the flag keeps parity. */
        } else {
            return usage();
        }
    }
    if (out_path == nullptr || rows < 0 || rows > 10'000'000 || rows_per_chunk < 1 ||
        rows_per_chunk > 10'000'000) {
        return usage();
    }
    struct aln_fixture fixture = {0};
    enum aln_status status = aln_fixture_build(rows, &fixture);
    struct aln_buf frame = {0};
    if (status == ALN_OK) {
        status = chunks ? aln_chunks_pack(&fixture.table, lane, (uint32_t)rows_per_chunk, &frame)
                        : aln_pack(&fixture.table, lane, 3, &frame);
    }
    if (status == ALN_OK && !save_file(out_path, frame.data, frame.len)) {
        status = ALN_ERR_IO;
    }
    if (status != ALN_OK) {
        fprintf(stderr, "error: %s\n", aln_status_text(status));
    }
    aln_buf_free(&frame);
    aln_fixture_free(&fixture);
    return status == ALN_OK ? 0 : 1;
}

static bool schema_equal(const struct aln_schema *left, const struct aln_schema *right) {
    if (left->ncols != right->ncols) {
        return false;
    }
    for (int64_t index = 0; index < left->ncols; ++index) {
        const struct aln_schema_field *a = &left->fields[index];
        const struct aln_schema_field *b = &right->fields[index];
        if (strcmp(a->name, b->name) != 0 || a->type != b->type ||
            a->nullable != b->nullable || a->precision != b->precision ||
            a->scale != b->scale || strcmp(a->timezone, b->timezone) != 0) {
            return false;
        }
    }
    return true;
}

static int unpack_command(int argc, char **argv) {
    const char *path = nullptr;
    bool as_json = false;
    for (int index = 0; index < argc; ++index) {
        if (strcmp(argv[index], "--json") == 0) {
            as_json = true;
        } else if (path == nullptr) {
            path = argv[index];
        } else {
            return usage();
        }
    }
    if (path == nullptr) {
        return usage();
    }
    struct aln_buf wire = {0};
    if (!load_file(path, &wire)) {
        fprintf(stderr, "error: %s\n", aln_status_text(ALN_ERR_IO));
        return 1;
    }
    /* An empty or zero length wire has no frame to read. The status check below
     * already rejects it, but the reader returns a header offset that is then
     * added to wire.data, and a static analyzer cannot prove the pointer is
     * valid on that path. Reject it explicitly, before any pointer arithmetic. */
    if (wire.len == 0u) {
        fprintf(stderr, "error: %s\n", aln_status_text(ALN_ERR_TRUNCATED));
        return 1;
    }
    struct aln_frame frame;
    size_t header_offset = 0;
    enum aln_status status = aln_frame_read(wire.data, wire.len, &frame, &header_offset);
    struct aln_header_reader header = {0};
    if (status == ALN_OK) {
        status = aln_header_read((const char *)wire.data + header_offset, frame.header_len,
                                 &header);
    }
    unsigned char schema_bytes[4096];
    size_t schema_len = 0;
    if (status == ALN_OK) {
        if (header.schema == nullptr || header.schema_len == 0u) {
            status = ALN_ERR_BAD_HEADER;
        } else {
            schema_len = aln_base64_decode(header.schema, header.schema_len, schema_bytes,
                                           sizeof schema_bytes);
            if (schema_len == 0u) {
                status = ALN_ERR_BAD_HEADER;
            }
        }
    }
    struct aln_schema schema = {0};
    if (status == ALN_OK) {
        status = aln_schema_decode(schema_bytes, schema_len, &schema);
    }
    struct aln_owned_table owned = {0};
    struct aln_schema ipc_schema = {0};
    struct aln_buf raw = {0};
    if (status == ALN_OK) {
        switch ((enum aln_lane)frame.lane) {
            case ALN_LANE_JSON:
                status = aln_json_decode(&schema, frame.payload, (size_t)frame.payload_len,
                                         &owned);
                break;
            case ALN_LANE_IPC:
                status = aln_ipc_decode(frame.payload, (size_t)frame.payload_len, &ipc_schema,
                                        &owned);
                if (status == ALN_OK && !schema_equal(&schema, &ipc_schema)) {
                    status = ALN_ERR_SCHEMA;
                }
                break;
            case ALN_LANE_IPC_ZSTD:
                status = aln_zstd_decode(frame.payload, (size_t)frame.payload_len,
                                         (size_t)frame.uncompressed_len, &raw);
                if (status == ALN_OK) {
                    status = aln_ipc_decode(raw.data, raw.len, &ipc_schema, &owned);
                }
                if (status == ALN_OK && !schema_equal(&schema, &ipc_schema)) {
                    status = ALN_ERR_SCHEMA;
                }
                break;
            default:
                status = ALN_ERR_UNSUPPORTED;
                break;
        }
    }
    if (status == ALN_OK) {
        if (as_json) {
            printf("{\"lane\":\"%s\",\"rows\":%" PRId64 ",\"columns\":%" PRId64
                   ",\"schema\":[",
                   lane_name((enum aln_lane)frame.lane), owned.table.rows, owned.table.ncols);
            for (int64_t index = 0; index < owned.table.ncols; ++index) {
                if (index != 0) {
                    putchar(',');
                }
                const struct aln_column *column = &owned.table.cols[index];
                printf("{\"name\":\"%s\",\"crc32\":%u}", column->name,
                       aln_column_digest(column, owned.table.rows));
            }
            printf("]}\n");
        } else {
            printf("ok %" PRId64 " rows, %" PRId64 " columns\n", owned.table.rows,
                   owned.table.ncols);
        }
    } else {
        fprintf(stderr, "error: %s\n", aln_status_text(status));
    }
    aln_owned_table_free(&owned);
    aln_schema_free(&ipc_schema);
    aln_buf_free(&raw);
    aln_schema_free(&schema);
    aln_buf_free(&wire);
    return status == ALN_OK ? 0 : 1;
}

static int payload_command(int argc, char **argv) {
    if (argc != 1) {
        return usage();
    }
    struct aln_buf wire = {0};
    if (!load_file(argv[0], &wire)) {
        fprintf(stderr, "error: %s\n", aln_status_text(ALN_ERR_IO));
        return 1;
    }
    struct aln_frame frame;
    size_t header_offset = 0;
    const enum aln_status status = aln_frame_read(wire.data, wire.len, &frame, &header_offset);
    if (status != ALN_OK) {
        fprintf(stderr, "error: %s\n", aln_status_text(status));
        aln_buf_free(&wire);
        return 1;
    }
    const bool ok = fwrite(frame.payload, 1, (size_t)frame.payload_len, stdout) ==
                    (size_t)frame.payload_len;
    aln_buf_free(&wire);
    return ok ? 0 : 1;
}

static int debug_schema_command(int argc, char **argv) {
    if (argc >= 1 && strcmp(argv[0], "fixture") == 0) {
        struct aln_schema schema = {0};
        struct aln_buf message = {0};
        enum aln_status status = aln_schema_build_fixture(&schema);
        if (status == ALN_OK) {
            status = aln_schema_encode(&schema, &message);
        }
        if (status == ALN_OK &&
            fwrite(message.data, 1, message.len, stdout) != message.len) {
            status = ALN_ERR_IO;
        }
        if (status != ALN_OK) {
            fprintf(stderr, "error: %s\n", aln_status_text(status));
        }
        aln_buf_free(&message);
        aln_schema_free(&schema);
        return status == ALN_OK ? 0 : 1;
    }
    if (argc >= 2 && strcmp(argv[0], "read") == 0) {
        struct aln_buf wire = {0};
        if (!load_file(argv[1], &wire)) {
            fprintf(stderr, "error: %s\n", aln_status_text(ALN_ERR_IO));
            return 1;
        }
        struct aln_schema schema = {0};
        const enum aln_status status = aln_schema_decode(wire.data, wire.len, &schema);
        if (status == ALN_OK) {
            printf("ok %" PRId64 " columns\n", schema.ncols);
        } else {
            fprintf(stderr, "error: %s\n", aln_status_text(status));
        }
        aln_schema_free(&schema);
        aln_buf_free(&wire);
        return status == ALN_OK ? 0 : 1;
    }
    return usage();
}

static int payload_frame_command(int argc, char **argv) {
    enum aln_lane lane = ALN_LANE_JSON;
    long rows = 3;
    const char *out_path = nullptr;
    for (int index = 0; index < argc; ++index) {
        if (strcmp(argv[index], "--lane") == 0) {
            if (++index >= argc || !parse_lane(argv[index], &lane)) {
                return usage();
            }
        } else if (strcmp(argv[index], "--rows") == 0) {
            if (++index >= argc) {
                return usage();
            }
            rows = strtol(argv[index], nullptr, 10);
        } else if (strcmp(argv[index], "--out") == 0) {
            if (++index >= argc) {
                return usage();
            }
            out_path = argv[index];
        } else {
            return usage();
        }
    }
    if (out_path == nullptr || rows < 0 || rows > 10'000'000) {
        return usage();
    }
    struct aln_fixture fixture = {0};
    enum aln_status status = aln_fixture_build(rows, &fixture);
    struct aln_buf payload = {0};
    struct aln_buf raw = {0};
    if (status == ALN_OK) {
        switch (lane) {
            case ALN_LANE_JSON:
                status = aln_json_encode(&fixture.table, &payload);
                break;
            case ALN_LANE_IPC: {
                struct aln_schema schema = {0};
                status = aln_schema_build_fixture(&schema);
                if (status == ALN_OK) {
                    status = aln_ipc_encode(&fixture.table, &schema, &payload);
                }
                aln_schema_free(&schema);
                break;
            }
            case ALN_LANE_IPC_ZSTD: {
                struct aln_schema schema = {0};
                status = aln_schema_build_fixture(&schema);
                if (status == ALN_OK) {
                    status = aln_ipc_encode(&fixture.table, &schema, &raw);
                }
                if (status == ALN_OK) {
                    status = aln_zstd_encode(raw.data, raw.len, 3, &payload);
                }
                aln_schema_free(&schema);
                break;
            }
            default:
                status = ALN_ERR_UNSUPPORTED;
                break;
        }
    }
    if (status == ALN_OK && !save_file(out_path, payload.data, payload.len)) {
        status = ALN_ERR_IO;
    }
    if (status != ALN_OK) {
        fprintf(stderr, "error: %s\n", aln_status_text(status));
    }
    aln_buf_free(&payload);
    aln_buf_free(&raw);
    aln_fixture_free(&fixture);
    return status == ALN_OK ? 0 : 1;
}

static enum aln_status decode_frame(const uint8_t *wire, size_t len, enum aln_lane lane) {
    struct aln_frame frame;
    size_t header_offset = 0;
    enum aln_status status = aln_frame_read(wire, len, &frame, &header_offset);
    struct aln_header_reader header = {0};
    if (status == ALN_OK) {
        status = aln_header_read((const char *)wire + header_offset, frame.header_len, &header);
    }
    unsigned char schema_bytes[4096];
    size_t schema_len = 0;
    if (status == ALN_OK) {
        if (header.schema == nullptr || header.schema_len == 0u) {
            status = ALN_ERR_BAD_HEADER;
        } else {
            schema_len = aln_base64_decode(header.schema, header.schema_len, schema_bytes,
                                           sizeof schema_bytes);
            if (schema_len == 0u) {
                status = ALN_ERR_BAD_HEADER;
            }
        }
    }
    struct aln_schema schema = {0};
    if (status == ALN_OK) {
        status = aln_schema_decode(schema_bytes, schema_len, &schema);
    }
    struct aln_owned_table owned = {0};
    struct aln_schema ipc_schema = {0};
    struct aln_buf raw = {0};
    if (status == ALN_OK) {
        switch (lane) {
            case ALN_LANE_JSON:
                status = aln_json_decode(&schema, frame.payload, (size_t)frame.payload_len,
                                         &owned);
                break;
            case ALN_LANE_IPC:
                status = aln_ipc_decode(frame.payload, (size_t)frame.payload_len, &ipc_schema,
                                        &owned);
                break;
            case ALN_LANE_IPC_ZSTD:
                status = aln_zstd_decode(frame.payload, (size_t)frame.payload_len,
                                         (size_t)frame.uncompressed_len, &raw);
                if (status == ALN_OK) {
                    status = aln_ipc_decode(raw.data, raw.len, &ipc_schema, &owned);
                }
                break;
            default:
                status = ALN_ERR_UNSUPPORTED;
                break;
        }
    }
    aln_owned_table_free(&owned);
    aln_schema_free(&ipc_schema);
    aln_buf_free(&raw);
    aln_schema_free(&schema);
    return status;
}

static int bench_command(int argc, char **argv) {
    long rows = 200'000;
    long repeats = 5;
    bool as_json = false;
    for (int index = 0; index < argc; ++index) {
        if (strcmp(argv[index], "--rows") == 0) {
            if (++index >= argc) {
                return usage();
            }
            rows = strtol(argv[index], nullptr, 10);
        } else if (strcmp(argv[index], "--repeats") == 0) {
            if (++index >= argc) {
                return usage();
            }
            repeats = strtol(argv[index], nullptr, 10);
        } else if (strcmp(argv[index], "--json") == 0) {
            as_json = true;
        } else {
            return usage();
        }
    }
    if (rows < 0 || rows > 10'000'000 || repeats < 1 || repeats > 100) {
        return usage();
    }
    struct aln_fixture fixture = {0};
    enum aln_status status = aln_fixture_build(rows, &fixture);
    if (status != ALN_OK) {
        fprintf(stderr, "error: %s\n", aln_status_text(status));
        return 1;
    }
    static const enum aln_lane lanes[3] = {ALN_LANE_JSON, ALN_LANE_IPC,
                                           ALN_LANE_IPC_ZSTD};
    double encode[3][100] = {{0}};
    double decode[3][100] = {{0}};
    size_t wire_bytes[3] = {0};
    long peak_rss[3] = {0};
    for (size_t lane_index = 0; lane_index < 3 && status == ALN_OK; ++lane_index) {
        struct aln_buf warm = {0};
        status = aln_pack(&fixture.table, lanes[lane_index], 3, &warm);
        if (status == ALN_OK) {
            status = decode_frame(warm.data, warm.len, lanes[lane_index]);
        }
        aln_buf_free(&warm);
        for (long repeat = 0; repeat < repeats && status == ALN_OK; ++repeat) {
            struct aln_buf frame = {0};
            struct timespec start;
            struct timespec end;
            clock_gettime(CLOCK_MONOTONIC, &start);
            status = aln_pack(&fixture.table, lanes[lane_index], 3, &frame);
            clock_gettime(CLOCK_MONOTONIC, &end);
            if (status == ALN_OK) {
                encode[lane_index][repeat] =
                    (double)(end.tv_sec - start.tv_sec) * 1000.0 +
                    (double)(end.tv_nsec - start.tv_nsec) / 1e6;
                wire_bytes[lane_index] = frame.len;
                clock_gettime(CLOCK_MONOTONIC, &start);
                status = decode_frame(frame.data, frame.len, lanes[lane_index]);
                clock_gettime(CLOCK_MONOTONIC, &end);
                if (status == ALN_OK) {
                    decode[lane_index][repeat] =
                        (double)(end.tv_sec - start.tv_sec) * 1000.0 +
                        (double)(end.tv_nsec - start.tv_nsec) / 1e6;
                }
            }
            aln_buf_free(&frame);
        }
        peak_rss[lane_index] = peak_rss_kb();
    }
    if (status == ALN_OK) {
        if (as_json) {
            printf("{\"rows\":%ld,\"repeats\":%ld,\"lanes\":{", rows, repeats);
            for (size_t lane_index = 0; lane_index < 3; ++lane_index) {
                if (lane_index != 0) {
                    putchar(',');
                }
                printf("\"%s\":{\"encode_ms\":[", lane_name(lanes[lane_index]));
                for (long repeat = 0; repeat < repeats; ++repeat) {
                    if (repeat != 0) {
                        putchar(',');
                    }
                    printf("%.6f", encode[lane_index][repeat]);
                }
                printf("],\"decode_ms\":[");
                for (long repeat = 0; repeat < repeats; ++repeat) {
                    if (repeat != 0) {
                        putchar(',');
                    }
                    printf("%.6f", decode[lane_index][repeat]);
                }
                printf("],\"wire_bytes\":%zu,\"peak_rss_kb\":%ld}", wire_bytes[lane_index],
                       peak_rss[lane_index]);
            }
            printf("}}\n");
        } else {
            for (size_t lane_index = 0; lane_index < 3; ++lane_index) {
                printf("%-9s encode_ms=%.3f decode_ms=%.3f wire_bytes=%zu\n",
                       lane_name(lanes[lane_index]), encode[lane_index][0],
                       decode[lane_index][0], wire_bytes[lane_index]);
            }
        }
    } else {
        fprintf(stderr, "error: %s\n", aln_status_text(status));
    }
    aln_fixture_free(&fixture);
    return status == ALN_OK ? 0 : 1;
}

static bool fuzz_status_ok(enum aln_status status) {
    switch (status) {
        case ALN_OK:
        case ALN_ERR_CHECKSUM:
        case ALN_ERR_BAD_HEADER:
        case ALN_ERR_TRUNCATED:
        case ALN_ERR_OVERSIZE:
        case ALN_ERR_UNKNOWN_LANE:
        case ALN_ERR_BAD_MAGIC:
        case ALN_ERR_BAD_VERSION:
        case ALN_ERR_SCHEMA:
        case ALN_ERR_UNSUPPORTED:
        case ALN_ERR_IPC:
        case ALN_ERR_ZSTD:
            return true;
        default:
            return false;
    }
}

static int fuzz_command(int argc, char **argv) {
    long iterations = 20000;
    for (int index = 0; index < argc; ++index) {
        if (strcmp(argv[index], "--iterations") == 0) {
            if (++index >= argc) {
                return usage();
            }
            iterations = strtol(argv[index], nullptr, 10);
        } else {
            return usage();
        }
    }
    if (iterations < 0 || iterations > 10'000'000) {
        return usage();
    }
    struct aln_buf frame = {0};
    if (!load_file("tests/fixtures/golden3.frame", &frame) || frame.len == 0u) {
        fprintf(stderr, "error: %s\n", aln_status_text(ALN_ERR_IO));
        aln_buf_free(&frame);
        return 1;
    }
    if (frame.len > 4096u) {
        fprintf(stderr, "error: %s\n", aln_status_text(ALN_ERR_OVERSIZE));
        aln_buf_free(&frame);
        return 1;
    }
    unsigned char copy[4096];
    uint32_t state = 0x12345678u;
    for (long iteration = 0; iteration < iterations; ++iteration) {
        memcpy(copy, frame.data, frame.len);
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        const size_t at = (size_t)state % frame.len;
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        copy[at] ^= (unsigned char)(state >> 24);
        struct aln_frame parsed = {0};
        size_t header_offset = 0;
        const enum aln_status status =
            aln_frame_read(copy, frame.len, &parsed, &header_offset);
        if (!fuzz_status_ok(status)) {
            fprintf(stderr, "error: unexpected status %s at iteration %ld\n",
                    aln_status_text(status), iteration);
            aln_buf_free(&frame);
            return 1;
        }
    }
    aln_buf_free(&frame);
    printf("RESULT: PASS iterations=%ld crashes=0\n", iterations);
    return 0;
}

static int shm_roundtrip_command(int argc, char **argv) {
    long rows = 500;
    for (int index = 0; index < argc; ++index) {
        if (strcmp(argv[index], "--rows") == 0) {
            if (++index >= argc) {
                return usage();
            }
            rows = strtol(argv[index], nullptr, 10);
        } else {
            return usage();
        }
    }
    if (rows < 0 || rows > 10'000'000) {
        return usage();
    }
    struct aln_fixture fixture = {0};
    enum aln_status status = aln_fixture_build(rows, &fixture);
    struct aln_schema schema = {0};
    if (status == ALN_OK) {
        status = aln_schema_build_fixture(&schema);
    }
    struct aln_buf payload = {0};
    if (status == ALN_OK) {
        status = aln_ipc_encode(&fixture.table, &schema, &payload);
    }
    struct aln_shm_descriptor descriptor = {0};
    const char *token = "0123456789abcdef0123456789abcdef";
    if (status == ALN_OK) {
        status = aln_shm_write(payload.data, payload.len, token, &descriptor);
    }
    struct aln_buf back = {0};
    if (status == ALN_OK) {
        status = aln_shm_read(&descriptor, token, &back);
    }
    if (status == ALN_OK && payload.len != 0u &&
        (back.len != payload.len || memcmp(back.data, payload.data, payload.len) != 0)) {
        status = ALN_ERR_CHECKSUM;
    }
    if (status != ALN_OK) {
        aln_shm_discard(&descriptor);
        fprintf(stderr, "error: %s\n", aln_status_text(status));
    } else {
        printf("RESULT: PASS shm rows=%ld\n", rows);
    }
    aln_buf_free(&back);
    aln_buf_free(&payload);
    aln_schema_free(&schema);
    aln_fixture_free(&fixture);
    return status == ALN_OK ? 0 : 1;
}

static int describe_command(void) {
    printf("{\"name\":\"arrowlane-c23\",\"version\":\"0.1.0\",\"lanes\":[\"json\",\"ipc\","
           "\"ipc-zstd\",\"shm\"],\"features\":[\"select\",\"pack\",\"unpack\",\"payload\","
           "\"chunks\",\"shm\"]}\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        return usage();
    }
    if (strcmp(argv[1], "--version") == 0) {
        printf("%s\n", CLI_VERSION);
        return 0;
    }
    if (strcmp(argv[1], "select") == 0) {
        return select_command(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "pack") == 0) {
        return pack_command(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "unpack") == 0) {
        return unpack_command(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "payload") == 0) {
        return payload_command(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "payload-frame") == 0) {
        return payload_frame_command(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "bench") == 0) {
        return bench_command(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "fuzz") == 0) {
        return fuzz_command(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "shm-roundtrip") == 0) {
        return shm_roundtrip_command(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "debug-schema") == 0) {
        return debug_schema_command(argc - 2, argv + 2);
    }
    if (strcmp(argv[1], "describe") == 0) {
        return describe_command();
    }
    return usage();
}
