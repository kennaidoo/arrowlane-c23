#include "aln.h"

#include <stdio.h>
#include <string.h>

static enum aln_status append_str(struct aln_buf *out, const char *text) {
    return aln_buf_append(out, text, strlen(text));
}

static void civil_from_days(int32_t days, int *year, unsigned *month, unsigned *day) {
    const int32_t z = days + 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const int y = (int)yoe + (int)era * 400;
    const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const unsigned mp = (5u * doy + 2u) / 153u;
    *day = doy - (153u * mp + 2u) / 5u + 1u;
    *month = (unsigned)((int)mp + (mp < 10u ? 3 : -9));
    *year = y + (*month <= 2u);
}

static void write_date(char *out, size_t cap, int32_t days) {
    int year = 0;
    unsigned month = 0;
    unsigned day = 0;
    civil_from_days(days, &year, &month, &day);
    snprintf(out, cap, "%04d-%02u-%02u", year, month, day);
}

static void write_timestamp(char *out, size_t cap, int64_t micros) {
    const int64_t seconds = micros / 1'000'000ll;
    const int64_t fraction = micros % 1'000'000ll;
    const int64_t days = seconds / 86'400ll;
    const int64_t rest = seconds % 86'400ll;
    int year = 0;
    unsigned month = 0;
    unsigned day = 0;
    civil_from_days((int32_t)days, &year, &month, &day);
    const unsigned hour = (unsigned)(rest / 3'600ll);
    const unsigned minute = (unsigned)((rest % 3'600ll) / 60ll);
    const unsigned second = (unsigned)(rest % 60ll);
    if (fraction == 0) {
        snprintf(out, cap, "%04d-%02u-%02uT%02u:%02u:%02u+00:00", year, month, day, hour,
                 minute, second);
    } else {
        snprintf(out, cap, "%04d-%02u-%02uT%02u:%02u:%02u.%06lld+00:00", year, month, day,
                 hour, minute, second, (long long)fraction);
    }
}

/* Approved table, see Lookup tables. 10^19 is the largest power that fits u64. */
static const uint64_t kPow10[20] = {
    1ull,
    10ull,
    100ull,
    1000ull,
    10000ull,
    100000ull,
    1000000ull,
    10000000ull,
    100000000ull,
    1000000000ull,
    10000000000ull,
    100000000000ull,
    1000000000000ull,
    10000000000000ull,
    100000000000000ull,
    1000000000000000ull,
    10000000000000000ull,
    100000000000000000ull,
    1000000000000000000ull,
    10000000000000000000ull};

uint64_t aln_pow10(unsigned power) {
    return power < 20u ? kPow10[power] : 0u;
}

static void write_decimal(char *out, size_t cap, const uint8_t *sixteen, int32_t scale) {
    int64_t raw = 0;
    memcpy(&raw, sixteen, sizeof raw);
    const bool negative = raw < 0;
    const uint64_t magnitude = negative ? (uint64_t)(-(raw + 1)) + 1u : (uint64_t)raw;
    const uint64_t divisor = aln_pow10((unsigned)(scale > 0 ? scale : 0));
    const uint64_t whole = magnitude / divisor;
    const uint64_t fraction = magnitude % divisor;
    if (scale > 0) {
        snprintf(out, cap, "%s%llu.%0*llu", negative ? "-" : "", (unsigned long long)whole,
                 (int)scale, (unsigned long long)fraction);
    } else {
        snprintf(out, cap, "%s%llu", negative ? "-" : "", (unsigned long long)whole);
    }
}

enum aln_status aln_json_encode(const struct aln_table *table, struct aln_buf *out) {
    if (table == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    for (int64_t row = 0; row < table->rows; ++row) {
        enum aln_status status = append_str(out, "{");
        if (status != ALN_OK) {
            return status;
        }
        for (int64_t col = 0; col < table->ncols; ++col) {
            const struct aln_column *column = &table->cols[col];
            if (col > 0) {
                status = append_str(out, ",");
                if (status != ALN_OK) {
                    return status;
                }
            }
            status = append_str(out, "\"");
            if (status == ALN_OK) {
                status = append_str(out, column->name);
            }
            if (status == ALN_OK) {
                status = append_str(out, "\":");
            }
            if (status != ALN_OK) {
                return status;
            }
            const bool valid = column->validity == nullptr || column->validity[row] != 0u;
            if (!valid) {
                status = append_str(out, "null");
                if (status != ALN_OK) {
                    return status;
                }
                continue;
            }
            switch (column->type) {
            case ALN_T_I64: {
                char scratch[32];
                const int written = snprintf(scratch, sizeof scratch, "%lld",
                                             (long long)((const int64_t *)column->values)[row]);
                if (written < 0 || (size_t)written >= sizeof scratch) {
                    return ALN_ERR_BUFFER_SMALL;
                }
                status = aln_buf_append(out, scratch, (size_t)written);
                break;
            }
            case ALN_T_F64: {
                char scratch[64];
                const size_t written =
                    aln_format_double(scratch, sizeof scratch, ((const double *)column->values)[row]);
                if (written == 0u) {
                    return ALN_ERR_BUFFER_SMALL;
                }
                status = aln_buf_append(out, scratch, written);
                break;
            }
            case ALN_T_BOOL: {
                const bool value = ((const uint8_t *)column->values)[row] != 0u;
                status = append_str(out, value ? "true" : "false");
                break;
            }
            case ALN_T_UTF8: {
                const int32_t start = column->offsets[row];
                const int32_t end = column->offsets[row + 1];
                if (start < 0 || end < start) {
                    return ALN_ERR_BAD_HEADER;
                }
                char scratch[256];
                const size_t written = aln_json_string(
                    scratch, sizeof scratch, (const char *)column->bytes + start,
                    (size_t)(end - start));
                if (written == 0u) {
                    return ALN_ERR_BUFFER_SMALL;
                }
                status = aln_buf_append(out, scratch, written);
                break;
            }
            case ALN_T_BINARY: {
                const int32_t start = column->offsets[row];
                const int32_t end = column->offsets[row + 1];
                if (start < 0 || end < start) {
                    return ALN_ERR_BAD_HEADER;
                }
                char scratch[64];
                const size_t written = aln_base64_encode(
                    column->bytes + start, (size_t)(end - start), scratch, sizeof scratch);
                if (written == 0u && end != start) {
                    return ALN_ERR_BUFFER_SMALL;
                }
                status = append_str(out, "{\"$\":\"bin\",\"v\":\"");
                if (status == ALN_OK) {
                    status = aln_buf_append(out, scratch, written);
                }
                if (status == ALN_OK) {
                    status = append_str(out, "\"}");
                }
                break;
            }
            case ALN_T_DATE32: {
                char scratch[32];
                write_date(scratch, sizeof scratch, ((const int32_t *)column->values)[row]);
                status = append_str(out, "{\"$\":\"date\",\"v\":\"");
                if (status == ALN_OK) {
                    status = append_str(out, scratch);
                }
                if (status == ALN_OK) {
                    status = append_str(out, "\"}");
                }
                break;
            }
            case ALN_T_DEC128: {
                if (column->scale < 0 || column->scale > 19) {
                    return ALN_ERR_BAD_HEADER;
                }
                char scratch[48];
                write_decimal(scratch, sizeof scratch,
                              (const uint8_t *)column->values + (size_t)row * 16u,
                              column->scale);
                status = append_str(out, "{\"$\":\"dec\",\"v\":\"");
                if (status == ALN_OK) {
                    status = append_str(out, scratch);
                }
                if (status == ALN_OK) {
                    status = append_str(out, "\"}");
                }
                break;
            }
            case ALN_T_TS_US: {
                char scratch[48];
                write_timestamp(scratch, sizeof scratch,
                                ((const int64_t *)column->values)[row]);
                status = append_str(out, "{\"$\":\"ts\",\"v\":\"");
                if (status == ALN_OK) {
                    status = append_str(out, scratch);
                }
                if (status == ALN_OK) {
                    status = append_str(out, "\"}");
                }
                break;
            }
            }
            if (status != ALN_OK) {
                return status;
            }
        }
        status = append_str(out, row + 1 < table->rows ? "}\n" : "}");
        if (status != ALN_OK) {
            return status;
        }
    }
    return ALN_OK;
}
