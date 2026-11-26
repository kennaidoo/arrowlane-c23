#include "test.h"

#include "aln.h"

#include <stdio.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

void test_shm_round_trip(void) {
    struct aln_buf data = {0};
    CHECK(aln_buf_append(&data, "payload", 7) == ALN_OK);
    const char *token = "0123456789abcdef0123456789abcdef";

    struct aln_shm_descriptor descriptor = {0};
    CHECK(aln_shm_write(data.data, data.len, token, &descriptor) == ALN_OK);
    CHECK(strncmp(descriptor.name, "al-", 3) == 0);
    CHECK(strlen(descriptor.name) == 35);
    CHECK(descriptor.length == 7);
    CHECK(descriptor.crc32 == aln_crc32(data.data, data.len));

    char path[128];
    snprintf(path, sizeof path, "/dev/shm/%s", descriptor.name);
    struct stat info;
    CHECK(stat(path, &info) == 0);
    CHECK((info.st_mode & 0777) == 0600);

    struct aln_buf back = {0};
    CHECK(aln_shm_read(&descriptor, token, &back) == ALN_OK);
    CHECK(back.len == 7);
    CHECK_BYTES(back.data, "payload", 7);
    CHECK(access(path, F_OK) != 0);
    aln_buf_free(&back);
    aln_buf_free(&data);
}

void test_shm_rejects(void) {
    struct aln_buf data = {0};
    CHECK(aln_buf_append(&data, "payload", 7) == ALN_OK);
    struct aln_shm_descriptor descriptor = {0};
    CHECK(aln_shm_write(data.data, data.len, "0123456789abcdef", &descriptor) == ALN_OK);
    struct aln_buf back = {0};
    CHECK(aln_shm_read(&descriptor, "ffffffffffffffff", &back) == ALN_ERR_AUTH);
    descriptor.crc32 ^= 1u;
    CHECK(aln_shm_read(&descriptor, "0123456789abcdef", &back) == ALN_ERR_CHECKSUM);
    aln_shm_discard(&descriptor);
    aln_buf_free(&data);
}

void test_shm_sweep(void) {
    struct aln_buf data = {0};
    CHECK(aln_buf_append(&data, "stale", 5) == ALN_OK);
    struct aln_shm_descriptor descriptor = {0};
    CHECK(aln_shm_write(data.data, data.len, "0123456789abcdef", &descriptor) == ALN_OK);
    char path[128];
    snprintf(path, sizeof path, "/dev/shm/%s", descriptor.name);
    CHECK(access(path, F_OK) == 0);
    CHECK(aln_shm_sweep(0.0) >= 1u);
    CHECK(access(path, F_OK) != 0);
    aln_buf_free(&data);
}

void test_shm_two_process(void) {
    int pipe_fds[2];
    CHECK(pipe(pipe_fds) == 0);
    const pid_t pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        close(pipe_fds[0]);
        struct aln_buf data = {0};
        if (aln_buf_append(&data, "child-payload", 13) != ALN_OK) {
            _exit(1);
        }
        struct aln_shm_descriptor descriptor = {0};
        const enum aln_status status = aln_shm_write(
            data.data, data.len, "0123456789abcdef0123456789abcdef", &descriptor);
        if (status == ALN_OK) {
            const ssize_t sent = write(pipe_fds[1], &descriptor, sizeof descriptor);
            (void)sent;
        }
        aln_buf_free(&data);
        close(pipe_fds[1]);
        _exit(status == ALN_OK ? 0 : 1);
    }
    close(pipe_fds[1]);
    struct aln_shm_descriptor descriptor = {0};
    CHECK(read(pipe_fds[0], &descriptor, sizeof descriptor) == (ssize_t)sizeof descriptor);
    int status = 0;
    CHECK(waitpid(pid, &status, 0) == pid);
    CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    struct aln_buf back = {0};
    CHECK(aln_shm_read(&descriptor, "0123456789abcdef0123456789abcdef", &back) == ALN_OK);
    CHECK(back.len == 13);
    CHECK_BYTES(back.data, "child-payload", 13);
    aln_buf_free(&back);
    close(pipe_fds[0]);
}
