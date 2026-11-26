#include "support.h"

#include <stdlib.h>
#include <string.h>

unsigned char *aln_read_file(FILE *file, size_t *len) {
    if (file == nullptr || len == nullptr) {
        return nullptr;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        return nullptr;
    }
    const long size = ftell(file);
    if (size < 0 || fseek(file, 0, SEEK_SET) != 0) {
        return nullptr;
    }
    unsigned char *data = malloc((size_t)size + 1u);
    if (data == nullptr) {
        return nullptr;
    }
    if (fread(data, 1, (size_t)size, file) != (size_t)size) {
        free(data);
        return nullptr;
    }
    data[size] = 0;
    *len = (size_t)size;
    return data;
}

uint32_t file_digest(const char *path, int index) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) {
        return 0;
    }
    char line[128];
    int at = 0;
    uint32_t value = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        if (at == index) {
            char *tab = strchr(line, '\t');
            if (tab != nullptr) {
                value = (uint32_t)strtoul(tab + 1, nullptr, 16);
            }
            break;
        }
        ++at;
    }
    fclose(file);
    return value;
}
