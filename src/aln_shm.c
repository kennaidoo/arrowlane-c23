#include "aln.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static const char *shm_dir(void) {
    const char *dir = getenv("ARROWLAND_SHM_DIR");
    return (dir != nullptr && dir[0] != '\0') ? dir : "/dev/shm";
}

static bool valid_name(const char *name) {
    if (name == nullptr || strncmp(name, "al-", 3) != 0 || strlen(name) != 35u) {
        return false;
    }
    for (size_t index = 3; index < 35u; ++index) {
        const char c = name[index];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return true;
}

static bool valid_token(const char *token) {
    const size_t len = strlen(token);
    if (len == 0u || len >= 64u) {
        return false;
    }
    for (size_t index = 0; index < len; ++index) {
        const unsigned char c = (unsigned char)token[index];
        if (c < 0x21u || c > 0x7Eu || c == '"' || c == '\\') {
            return false;
        }
    }
    return true;
}

static bool make_name(char *name, size_t cap) {
    unsigned char bytes[16];
    if (cap < 36u || getrandom(bytes, sizeof bytes, 0) != (ssize_t)sizeof bytes) {
        return false;
    }
    static const char kHex[] = "0123456789abcdef";
    memcpy(name, "al-", 3);
    for (size_t index = 0; index < 16u; ++index) {
        name[3u + index * 2u] = kHex[bytes[index] >> 4];
        name[4u + index * 2u] = kHex[bytes[index] & 0x0Fu];
    }
    name[35] = '\0';
    return true;
}

static bool build_path(char *out, size_t cap, const char *name) {
    const int written = snprintf(out, cap, "%s/%s", shm_dir(), name);
    return written > 0 && (size_t)written < cap;
}

static bool token_equal(const char *left, const char *right) {
    const size_t left_len = strlen(left);
    const size_t right_len = strlen(right);
    if (left_len != right_len) {
        return false;
    }
    unsigned char diff = 0;
    for (size_t index = 0; index < left_len; ++index) {
        diff |= (unsigned char)(left[index] ^ right[index]);
    }
    return diff == 0;
}

enum aln_status aln_shm_write(const uint8_t *data, size_t len, const char *token,
                              struct aln_shm_descriptor *out) {
    if (out == nullptr || token == nullptr || !valid_token(token) ||
        (data == nullptr && len != 0u)) {
        return ALN_ERR_INVALID;
    }
    if (len > ALN_MAX_SEGMENT_BYTES) {
        return ALN_ERR_OVERSIZE;
    }
    memset(out, 0, sizeof *out);
    char name[40];
    char path[512];
    int fd = -1;
    for (int attempt = 0; attempt < 8; ++attempt) {
        if (!make_name(name, sizeof name) || !build_path(path, sizeof path, name)) {
            return ALN_ERR_SHM;
        }
        fd = open(path, O_CREAT | O_EXCL | O_RDWR, 0600);
        if (fd >= 0) {
            break;
        }
        if (errno != EEXIST) {
            return ALN_ERR_SHM;
        }
    }
    if (fd < 0) {
        return ALN_ERR_SHM;
    }
    if (ftruncate(fd, (off_t)len) != 0) {
        close(fd);
        unlink(path);
        return ALN_ERR_SHM;
    }
    size_t written = 0;
    while (written < len) {
        const ssize_t n = write(fd, data + written, len - written);
        if (n <= 0) {
            close(fd);
            unlink(path);
            return ALN_ERR_SHM;
        }
        written += (size_t)n;
    }
    if (close(fd) != 0) {
        unlink(path);
        return ALN_ERR_SHM;
    }
    memcpy(out->name, name, 36u);
    out->length = len;
    out->crc32 = aln_crc32(data, len);
    out->offset = 0;
    memcpy(out->token, token, strlen(token) + 1u);
    return ALN_OK;
}

enum aln_status aln_shm_read(const struct aln_shm_descriptor *descriptor,
                             const char *token, struct aln_buf *out) {
    if (descriptor == nullptr || token == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    if (!valid_name(descriptor->name) || !valid_token(token)) {
        return ALN_ERR_INVALID;
    }
    if (!token_equal(descriptor->token, token)) {
        return ALN_ERR_AUTH;
    }
    char path[512];
    if (!build_path(path, sizeof path, descriptor->name)) {
        return ALN_ERR_SHM;
    }
    const int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return ALN_ERR_SHM;
    }
    struct stat info;
    if (fstat(fd, &info) != 0 || info.st_size < 0) {
        close(fd);
        unlink(path);
        return ALN_ERR_SHM;
    }
    const uint64_t size = (uint64_t)info.st_size;
    if (descriptor->offset > size || descriptor->length > size - descriptor->offset) {
        close(fd);
        unlink(path);
        return ALN_ERR_SHM;
    }
    if (descriptor->length == 0u) {
        close(fd);
        unlink(path);
        aln_buf_free(out);
        return ALN_OK;
    }
    void *map = mmap(nullptr, (size_t)size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (map == MAP_FAILED) {
        unlink(path);
        return ALN_ERR_SHM;
    }
    const uint8_t *window = (const uint8_t *)map + descriptor->offset;
    const uint32_t crc = aln_crc32(window, (size_t)descriptor->length);
    if (crc != descriptor->crc32) {
        munmap(map, (size_t)size);
        unlink(path);
        return ALN_ERR_CHECKSUM;
    }
    const enum aln_status status =
        aln_buf_append(out, window, (size_t)descriptor->length);
    munmap(map, (size_t)size);
    unlink(path);
    return status;
}

void aln_shm_discard(const struct aln_shm_descriptor *descriptor) {
    if (descriptor == nullptr || !valid_name(descriptor->name)) {
        return;
    }
    char path[512];
    if (build_path(path, sizeof path, descriptor->name)) {
        unlink(path);
    }
}

size_t aln_shm_sweep(double ttl_seconds) {
    DIR *dir = opendir(shm_dir());
    if (dir == nullptr) {
        return 0;
    }
    size_t removed = 0;
    const time_t now = time(nullptr);
    struct dirent *entry = nullptr;
    char path[512];
    while ((entry = readdir(dir)) != nullptr) {
        if (!valid_name(entry->d_name)) {
            continue;
        }
        if (!build_path(path, sizeof path, entry->d_name)) {
            continue;
        }
        struct stat info;
        if (stat(path, &info) != 0) {
            continue;
        }
        if (ttl_seconds > 0.0 && (double)(now - info.st_mtime) < ttl_seconds) {
            continue;
        }
        if (unlink(path) == 0) {
            ++removed;
        }
    }
    closedir(dir);
    return removed;
}
