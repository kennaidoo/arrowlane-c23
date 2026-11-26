#include "aln.h"

#include <string.h>

static bool append_u32(struct aln_buf *buf, uint32_t value) {
    const uint8_t bytes[4] = {
        (uint8_t)(value & 0xFFu),
        (uint8_t)((value >> 8) & 0xFFu),
        (uint8_t)((value >> 16) & 0xFFu),
        (uint8_t)((value >> 24) & 0xFFu),
    };
    return aln_buf_append(buf, bytes, sizeof bytes) == ALN_OK;
}

static bool append_u64(struct aln_buf *buf, uint64_t value) {
    uint8_t bytes[8];
    for (unsigned index = 0; index < 8u; ++index) {
        bytes[index] = (uint8_t)((value >> (8u * index)) & 0xFFu);
    }
    return aln_buf_append(buf, bytes, sizeof bytes) == ALN_OK;
}

uint32_t aln_column_digest(const struct aln_column *column, int64_t rows) {
    if (column == nullptr || rows < 0) {
        return 0;
    }
    struct aln_buf buf = {0};
    bool ok = true;
    for (int64_t row = 0; row < rows && ok; ++row) {
        const bool valid = column->validity == nullptr || column->validity[row] != 0u;
        const uint8_t tag = valid ? 1u : 0u;
        ok = aln_buf_append(&buf, &tag, 1u) == ALN_OK;
        if (!ok || !valid) {
            continue;
        }
        switch (column->type) {
        case ALN_T_I64: {
            int64_t value = 0;
            memcpy(&value, (const uint8_t *)column->values + (size_t)row * 8u, 8u);
            ok = append_u64(&buf, (uint64_t)value);
            break;
        }
        case ALN_T_F64: {
            uint64_t bits = 0;
            memcpy(&bits, (const uint8_t *)column->values + (size_t)row * 8u, 8u);
            ok = append_u64(&buf, bits);
            break;
        }
        case ALN_T_BOOL: {
            const uint8_t value = ((const uint8_t *)column->values)[row] != 0u ? 1u : 0u;
            ok = aln_buf_append(&buf, &value, 1u) == ALN_OK;
            break;
        }
        case ALN_T_UTF8:
        case ALN_T_BINARY: {
            const int32_t start = column->offsets[row];
            const int32_t end = column->offsets[row + 1];
            if (start < 0 || end < start) {
                ok = false;
                break;
            }
            ok = append_u32(&buf, (uint32_t)(end - start));
            if (ok) {
                ok = aln_buf_append(&buf, column->bytes + start, (size_t)(end - start)) ==
                     ALN_OK;
            }
            break;
        }
        case ALN_T_DATE32: {
            int32_t value = 0;
            memcpy(&value, (const uint8_t *)column->values + (size_t)row * 4u, 4u);
            ok = append_u32(&buf, (uint32_t)value);
            break;
        }
        case ALN_T_DEC128: {
            ok = aln_buf_append(&buf, (const uint8_t *)column->values + (size_t)row * 16u,
                                16u) == ALN_OK;
            break;
        }
        case ALN_T_TS_US: {
            int64_t value = 0;
            memcpy(&value, (const uint8_t *)column->values + (size_t)row * 8u, 8u);
            ok = append_u64(&buf, (uint64_t)value);
            break;
        }
        }
    }
    const uint32_t crc = ok ? aln_crc32(buf.data, buf.len) : 0u;
    aln_buf_free(&buf);
    return crc;
}

int32_t aln_days_from_civil(int year, unsigned month, unsigned day) {
    const int y = year - (month <= 2u);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned mp = (month > 2u) ? (month - 3u) : (month + 9u);
    const unsigned doy = (153u * mp + 2u) / 5u + day - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return (int32_t)(era * 146097 + (int)doe - 719468);
}

int64_t aln_micros_from_civil(int year, unsigned month, unsigned day, unsigned hour,
                              unsigned minute, unsigned second) {
    const int32_t days = aln_days_from_civil(year, month, day);
    return (int64_t)days * 86'400'000'000ll + (int64_t)hour * 3'600'000'000ll +
           (int64_t)minute * 60'000'000ll + (int64_t)second * 1'000'000ll;
}

/* Approved table, see Lookup tables. Row 0 is a common year, row 1 is a leap year. */
static const uint16_t kMonthStart[2][13] = {
    {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365},
    {0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335, 366},
};

uint16_t aln_month_start(unsigned leap, unsigned month) {
    if (month < 1u || month > 12u) {
        return 0u;
    }
    return kMonthStart[leap ? 1u : 0u][month - 1u];
}

unsigned aln_days_in_month(int year, unsigned month) {
    if (month < 1u || month > 12u) {
        return 0u;
    }
    const unsigned leap = ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0) ? 1u : 0u;
    return (unsigned)(kMonthStart[leap][month] - kMonthStart[leap][month - 1u]);
}
