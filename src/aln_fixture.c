#include "aln.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *grab(struct aln_fixture *out, size_t count, size_t size) {
    void *block = calloc(count, size);
    if (block == nullptr) {
        return nullptr;
    }
    out->blocks[out->nblocks++] = block;
    return block;
}

enum aln_status aln_fixture_build(int64_t rows, struct aln_fixture *out) {
    if (out == nullptr || rows < 0 || rows > 10'000'000) {
        return ALN_ERR_INVALID;
    }
    memset(out, 0, sizeof *out);
    const size_t n = rows > 0 ? (size_t)rows : 1u;
    int64_t *id = grab(out, n, sizeof *id);
    double *score = grab(out, n, sizeof *score);
    uint8_t *ok = grab(out, n, sizeof *ok);
    int32_t *day = grab(out, n, sizeof *day);
    int64_t *ts = grab(out, n, sizeof *ts);
    uint8_t *amount = grab(out, n, 16u);
    uint8_t *name_validity = grab(out, n, 1u);
    int32_t *name_offsets = grab(out, n + 1u, sizeof *name_offsets);
    char *name_bytes = grab(out, n, 16u);
    int32_t *blob_offsets = grab(out, n + 1u, sizeof *blob_offsets);
    uint8_t *blob_bytes = grab(out, n, 3u);
    if (id == nullptr || score == nullptr || ok == nullptr || day == nullptr ||
        ts == nullptr || amount == nullptr || name_validity == nullptr ||
        name_offsets == nullptr || name_bytes == nullptr || blob_offsets == nullptr ||
        blob_bytes == nullptr) {
        aln_fixture_free(out);
        return ALN_ERR_NOMEM;
    }

    size_t used = 0;
    name_offsets[0] = 0;
    for (int64_t index = 0; index < rows; ++index) {
        id[index] = index;
        score[index] = (double)index / 3.0;
        ok[index] = (index % 2 == 0) ? 1u : 0u;
        day[index] = aln_days_from_civil(2026, 1u, (unsigned)(index % 28) + 1u);
        ts[index] = 1'793'188'800'000'000ll;
        amount[(size_t)index * 16u] = 0xD2u;
        amount[(size_t)index * 16u + 1u] = 0x04u;

        const bool valid = (index % 7) != 0;
        name_validity[index] = valid ? 1u : 0u;
        if (valid) {
            const int written = snprintf(name_bytes + used, n * 16u - used, "row-%lld",
                                         (long long)index);
            if (written < 0 || (size_t)written >= n * 16u - used) {
                aln_fixture_free(out);
                return ALN_ERR_NOMEM;
            }
            used += (size_t)written;
        }
        name_offsets[index + 1] = (int32_t)used;

        blob_offsets[index] = (int32_t)((size_t)index * 3u);
        blob_bytes[(size_t)index * 3u] = 0u;
        blob_bytes[(size_t)index * 3u + 1u] = 1u;
        blob_bytes[(size_t)index * 3u + 2u] = 2u;
    }
    blob_offsets[rows] = (int32_t)((size_t)rows * 3u);

    out->cols[0] = (struct aln_column){.name = "id", .type = ALN_T_I64, .values = id};
    out->cols[1] = (struct aln_column){.name = "name",
                                       .type = ALN_T_UTF8,
                                       .validity = name_validity,
                                       .offsets = name_offsets,
                                       .bytes = (const uint8_t *)name_bytes};
    out->cols[2] = (struct aln_column){.name = "score", .type = ALN_T_F64, .values = score};
    out->cols[3] = (struct aln_column){.name = "ok", .type = ALN_T_BOOL, .values = ok};
    out->cols[4] = (struct aln_column){.name = "day", .type = ALN_T_DATE32, .values = day};
    out->cols[5] = (struct aln_column){
        .name = "amount", .type = ALN_T_DEC128, .values = amount, .scale = 2};
    out->cols[6] = (struct aln_column){
        .name = "ts", .type = ALN_T_TS_US, .values = ts, .timezone = "UTC"};
    out->cols[7] = (struct aln_column){.name = "blob",
                                       .type = ALN_T_BINARY,
                                       .offsets = blob_offsets,
                                       .bytes = blob_bytes};
    out->table = (struct aln_table){.rows = rows, .ncols = 8, .cols = out->cols};
    out->rows = rows;
    return ALN_OK;
}

void aln_fixture_free(struct aln_fixture *fixture) {
    if (fixture == nullptr) {
        return;
    }
    for (size_t index = 0; index < fixture->nblocks; ++index) {
        free(fixture->blocks[index]);
    }
    memset(fixture, 0, sizeof *fixture);
}
