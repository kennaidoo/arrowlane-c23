/* CRC-32, the polynomial zlib calls crc32: reflected 0xEDB88320, init all ones,
 * final xor all ones. Slicing by eight, with the tables built once at start up.
 */
#include "aln.h"

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

static uint32_t g_tables[8][256];
static pthread_once_t g_crc_once = PTHREAD_ONCE_INIT;

static void build_tables(void) {
    for (uint32_t index = 0; index < 256; ++index) {
        uint32_t value = index;
        for (int bit = 0; bit < 8; ++bit) {
            value = (value & 1u) ? (ALN_CRC32_POLYNOMIAL ^ (value >> 1)) : (value >> 1);
        }
        g_tables[0][index] = value;
    }
    for (uint32_t index = 0; index < 256; ++index) {
        uint32_t value = g_tables[0][index];
        for (int slice = 1; slice < 8; ++slice) {
            value = g_tables[0][value & 0xFFu] ^ (value >> 8);
            g_tables[slice][index] = value;
        }
    }
}

static uint32_t load_le32(const unsigned char *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

uint32_t aln_crc32(const unsigned char *data, size_t len) {
    (void)pthread_once(&g_crc_once, build_tables);
    uint32_t crc = 0xFFFFFFFFu;
    const unsigned char *cursor = data;

    while (len >= 8) {
        const uint32_t low = crc ^ load_le32(cursor);
        crc = g_tables[7][low & 0xFFu] ^ g_tables[6][(low >> 8) & 0xFFu] ^
              g_tables[5][(low >> 16) & 0xFFu] ^ g_tables[4][(low >> 24) & 0xFFu] ^
              g_tables[3][cursor[4]] ^ g_tables[2][cursor[5]] ^ g_tables[1][cursor[6]] ^
              g_tables[0][cursor[7]];
        cursor += 8;
        len -= 8;
    }
    while (len > 0) {
        crc = g_tables[0][(crc ^ *cursor) & 0xFFu] ^ (crc >> 8);
        ++cursor;
        --len;
    }
    return crc ^ 0xFFFFFFFFu;
}
