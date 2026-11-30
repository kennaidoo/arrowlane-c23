#include "test.h"

#include "aln.h"

void alloc_fail_after(long calls);
long alloc_live(void);

void test_alloc_failures_schema(void) {
    int leaks = 0;
    for (long limit = 0; limit <= 4; ++limit) {
        alloc_fail_after(limit);
        struct aln_schema schema = {0};
        const enum aln_status status = aln_schema_build_fixture(&schema);
        aln_schema_free(&schema);
        alloc_fail_after(-1);
        if (status != ALN_OK && status != ALN_ERR_NOMEM) {
            CHECK(0);
        }
        if (alloc_live() != 0) {
            ++leaks;
        }
    }
    CHECK(leaks == 0);
}

void test_alloc_failures_json(void) {
    static const unsigned char kPayload[] = {
#embed "fixtures/golden3.payload"
    };
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    const long baseline = alloc_live();
    int leaks = 0;
    for (long limit = 0; limit <= 200; ++limit) {
        alloc_fail_after(limit);
        struct aln_owned_table decoded = {0};
        const enum aln_status status =
            aln_json_decode(&schema, kPayload, sizeof kPayload, &decoded);
        aln_owned_table_free(&decoded);
        alloc_fail_after(-1);
        if (status != ALN_OK && status != ALN_ERR_NOMEM &&
            status != ALN_ERR_OVERSIZE && status != ALN_ERR_BAD_HEADER) {
            CHECK(0);
        }
        if (alloc_live() != baseline) {
            ++leaks;
        }
    }
    CHECK(leaks == 0);
    aln_schema_free(&schema);
    CHECK(alloc_live() == 0);
}

void test_alloc_failures_frame(void) {
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    int leaks = 0;
    for (long limit = 0; limit <= 200; ++limit) {
        alloc_fail_after(limit);
        struct aln_frame frame = {0};
        size_t header_offset = 0;
        const enum aln_status status =
            aln_frame_read(kFrame, sizeof kFrame, &frame, &header_offset);
        alloc_fail_after(-1);
        if (status != ALN_OK && status != ALN_ERR_NOMEM &&
            status != ALN_ERR_OVERSIZE) {
            CHECK(0);
        }
        if (alloc_live() != 0) {
            ++leaks;
        }
    }
    CHECK(leaks == 0);
}

void test_alloc_failures_ipc(void) {
    static const unsigned char kIpc[] = {
#embed "fixtures/fixture3.ipc"
    };
    int leaks = 0;
    for (long limit = 0; limit <= 200; ++limit) {
        alloc_fail_after(limit);
        struct aln_schema schema = {0};
        struct aln_owned_table decoded = {0};
        const enum aln_status status =
            aln_ipc_decode(kIpc, sizeof kIpc, &schema, &decoded);
        aln_owned_table_free(&decoded);
        aln_schema_free(&schema);
        alloc_fail_after(-1);
        if (status != ALN_OK && status != ALN_ERR_NOMEM &&
            status != ALN_ERR_SCHEMA && status != ALN_ERR_IPC) {
            CHECK(0);
        }
        if (alloc_live() != 0) {
            ++leaks;
        }
    }
    CHECK(leaks == 0);
}

void test_alloc_failures_pack(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(3, &fixture) == ALN_OK);
    const long baseline = alloc_live();
    int leaks = 0;
    for (long limit = 0; limit <= 200; ++limit) {
        alloc_fail_after(limit);
        struct aln_buf frame = {0};
        const enum aln_status status = aln_pack(&fixture.table, ALN_LANE_JSON, 3, &frame);
        aln_buf_free(&frame);
        alloc_fail_after(-1);
        if (status != ALN_OK && status != ALN_ERR_NOMEM) {
            CHECK(0);
        }
        if (alloc_live() != baseline) {
            ++leaks;
        }
    }
    CHECK(leaks == 0);
    aln_fixture_free(&fixture);
    CHECK(alloc_live() == 0);
}
