/* JSON string escaping, byte for byte what the Python reference writes. */
#include "aln.h"

#include <string.h>

size_t aln_json_string(char *out, size_t cap, const char *text, size_t len) {
    static const char kHex[] = "0123456789abcdef";
    size_t used = 0;
    const size_t limit = (cap == 0u) ? 0u : cap - 1u;

#define ALN_PUT(character)                                                                  \
    do {                                                                                    \
        if (used >= limit) {                                                                \
            return 0;                                                                       \
        }                                                                                   \
        out[used++] = (character);                                                          \
    } while (0)

    ALN_PUT('"');
    for (size_t index = 0; index < len; ++index) {
        const unsigned char value = (unsigned char)text[index];
        switch (value) {
        case '"':
            ALN_PUT('\\');
            ALN_PUT('"');
            break;
        case '\\':
            ALN_PUT('\\');
            ALN_PUT('\\');
            break;
        case '\b':
            ALN_PUT('\\');
            ALN_PUT('b');
            break;
        case '\f':
            ALN_PUT('\\');
            ALN_PUT('f');
            break;
        case '\n':
            ALN_PUT('\\');
            ALN_PUT('n');
            break;
        case '\r':
            ALN_PUT('\\');
            ALN_PUT('r');
            break;
        case '\t':
            ALN_PUT('\\');
            ALN_PUT('t');
            break;
        default:
            if (value < 0x20u) {
                ALN_PUT('\\');
                ALN_PUT('u');
                ALN_PUT('0');
                ALN_PUT('0');
                ALN_PUT(kHex[value >> 4]);
                ALN_PUT(kHex[value & 0x0Fu]);
            } else {
                ALN_PUT((char)value);
            }
            break;
        }
    }
    ALN_PUT('"');
#undef ALN_PUT
    out[used] = '\0';
    return used;
}
