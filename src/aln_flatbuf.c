#include "aln.h"

static bool range(const struct aln_fb *fb, size_t at, size_t size) {
    return at <= fb->len && size <= fb->len - at;
}

static uint16_t u16le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t u32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int16_t i16le(const uint8_t *p) {
    return (int16_t)u16le(p);
}

static int32_t i32le(const uint8_t *p) {
    return (int32_t)u32le(p);
}

static int64_t i64le(const uint8_t *p) {
    const uint64_t low = u32le(p);
    const uint64_t high = u32le(p + 4);
    return (int64_t)(low | (high << 32));
}

bool aln_fb_table_at(const struct aln_fb *fb, size_t pos, struct aln_fb_table *out) {
    if (fb == nullptr || out == nullptr || !range(fb, pos, 4)) {
        return false;
    }
    const int32_t offset = i32le(fb->base + pos);
    const int64_t vtable = (int64_t)pos - (int64_t)offset;
    if (vtable < 0 || (uint64_t)vtable + 4u > fb->len) {
        return false;
    }
    const uint16_t vtable_bytes = u16le(fb->base + (size_t)vtable);
    const uint16_t table_bytes = u16le(fb->base + (size_t)vtable + 2);
    if (vtable_bytes < 4u || (vtable_bytes & 1u) != 0u ||
        (size_t)vtable + (size_t)vtable_bytes > fb->len) {
        return false;
    }
    if (table_bytes < 4u || (size_t)pos + (size_t)table_bytes > fb->len) {
        return false;
    }
    if ((size_t)vtable < pos) {
        if ((size_t)vtable + (size_t)vtable_bytes > pos) {
            return false;
        }
    } else if ((size_t)vtable < (size_t)pos + (size_t)table_bytes) {
        return false;
    }
    out->pos = pos;
    out->vtable = (size_t)vtable;
    out->vtable_bytes = vtable_bytes;
    out->table_bytes = table_bytes;
    return true;
}

bool aln_fb_root(const struct aln_fb *fb, struct aln_fb_table *out) {
    if (fb == nullptr || out == nullptr || fb->len < 4) {
        return false;
    }
    const uint32_t pos = u32le(fb->base);
    if (pos >= fb->len) {
        return false;
    }
    return aln_fb_table_at(fb, pos, out);
}

bool aln_fb_field(const struct aln_fb *fb, const struct aln_fb_table *table, uint16_t slot,
                  size_t *out) {
    const size_t entry = 4u + 2u * (size_t)slot;
    if (entry + 2u > table->vtable_bytes) {
        return false;
    }
    const uint16_t offset = u16le(fb->base + table->vtable + entry);
    if (offset == 0u) {
        return false;
    }
    if (offset < 4u || (size_t)offset >= (size_t)table->table_bytes) {
        return false;
    }
    const size_t position = table->pos + offset;
    if (position + 1u > table->pos + (size_t)table->table_bytes) {
        return false;
    }
    *out = position;
    return true;
}

bool aln_fb_slot_present(const struct aln_fb *fb, const struct aln_fb_table *table,
                         uint16_t slot) {
    if (fb == nullptr || table == nullptr) {
        return false;
    }
    const size_t entry = 4u + 2u * (size_t)slot;
    if (entry + 2u > table->vtable_bytes) {
        return false;
    }
    return u16le(fb->base + table->vtable + entry) != 0u;
}

bool aln_fb_target(const struct aln_fb *fb, const struct aln_fb_table *table, uint16_t slot,
                   size_t *out) {
    size_t position = 0;
    if (!aln_fb_field(fb, table, slot, &position) || !range(fb, position, 4)) {
        return false;
    }
    const uint32_t offset = u32le(fb->base + position);
    if (offset < 4u) {
        return false;
    }
    const size_t result = position + offset;
    if (result + 4u > fb->len) {
        return false;
    }
    *out = result;
    return true;
}

bool aln_fb_u8_at(const struct aln_fb *fb, size_t at, uint8_t *out) {
    if (!range(fb, at, 1)) {
        return false;
    }
    *out = fb->base[at];
    return true;
}

bool aln_fb_i16_at(const struct aln_fb *fb, size_t at, int16_t *out) {
    if (!range(fb, at, 2)) {
        return false;
    }
    *out = i16le(fb->base + at);
    return true;
}

bool aln_fb_i32_at(const struct aln_fb *fb, size_t at, int32_t *out) {
    if (!range(fb, at, 4)) {
        return false;
    }
    *out = i32le(fb->base + at);
    return true;
}

bool aln_fb_i64_at(const struct aln_fb *fb, size_t at, int64_t *out) {
    if (!range(fb, at, 8)) {
        return false;
    }
    *out = i64le(fb->base + at);
    return true;
}

bool aln_fb_string(const struct aln_fb *fb, const struct aln_fb_table *table, uint16_t slot,
                   const char **text, size_t *len) {
    size_t position = 0;
    if (!aln_fb_target(fb, table, slot, &position) || !range(fb, position, 4)) {
        return false;
    }
    const uint32_t length = u32le(fb->base + position);
    const size_t start = position + 4;
    if (!range(fb, start, (size_t)length) ||
        start + (size_t)length >= fb->len ||
        fb->base[start + (size_t)length] != 0u) {
        return false;
    }
    *text = (const char *)fb->base + start;
    *len = (size_t)length;
    return true;
}

bool aln_fb_vector(const struct aln_fb *fb, const struct aln_fb_table *table, uint16_t slot,
                   uint32_t *count, size_t *data) {
    size_t position = 0;
    if (!aln_fb_target(fb, table, slot, &position) || !range(fb, position, 4)) {
        return false;
    }
    const uint32_t length = u32le(fb->base + position);
    const size_t start = position + 4;
    if (start > fb->len || (size_t)length > (fb->len - start) / 4u) {
        return false;
    }
    *count = length;
    *data = start;
    return true;
}

bool aln_fb_element(const struct aln_fb *fb, size_t data, uint32_t index, size_t *out) {
    const size_t field_pos = data + 4u * (size_t)index;
    if (!range(fb, field_pos, 4)) {
        return false;
    }
    const uint32_t offset = u32le(fb->base + field_pos);
    if (offset < 4u) {
        return false;
    }
    const size_t result = field_pos + offset;
    if (result + 4u > fb->len) {
        return false;
    }
    *out = result;
    return true;
}
