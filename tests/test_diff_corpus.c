#include "test.h"

#include "aln.h"

static const unsigned char kCase484[] = {
#embed "fixtures/mutations/484.aln"
};

static const unsigned char kCase620[] = {
#embed "fixtures/mutations/620.aln"
};

static const unsigned char kCase636[] = {
#embed "fixtures/mutations/636.aln"
};

static bool frame_schema(const unsigned char *wire, size_t len,
                         struct aln_frame *frame, struct aln_schema *schema) {
    size_t header_offset = 0;
    if (aln_frame_read(wire, len, frame, &header_offset) != ALN_OK) {
        return false;
    }
    struct aln_header_reader header = {0};
    if (aln_header_read((const char *)wire + header_offset, frame->header_len,
                        &header) != ALN_OK) {
        return false;
    }
    if (header.schema == nullptr || header.schema_len == 0u) {
        return false;
    }
    unsigned char bytes[4096];
    const size_t bytes_len =
        aln_base64_decode(header.schema, header.schema_len, bytes, sizeof bytes);
    if (bytes_len == 0u) {
        return false;
    }
    return aln_schema_decode(bytes, bytes_len, schema) == ALN_OK;
}

void test_differential_reject_484(void) {
    struct aln_frame frame = {0};
    struct aln_schema header_schema = {0};
    CHECK(frame_schema(kCase484, sizeof kCase484, &frame, &header_schema));
    aln_schema_free(&header_schema);
    struct aln_schema payload_schema = {0};
    struct aln_owned_table owned = {0};
    CHECK(aln_ipc_decode(frame.payload, (size_t)frame.payload_len, &payload_schema,
                         &owned) != ALN_OK);
    /* On failure aln_ipc_decode frees payload_schema and owned. */
}

void test_differential_reject_620(void) {
    struct aln_frame frame = {0};
    struct aln_schema header_schema = {0};
    CHECK(frame_schema(kCase620, sizeof kCase620, &frame, &header_schema));
    aln_schema_free(&header_schema);
    struct aln_buf raw = {0};
    CHECK(aln_zstd_decode(frame.payload, (size_t)frame.payload_len,
                          (size_t)frame.uncompressed_len, &raw) == ALN_OK);
    struct aln_schema payload_schema = {0};
    struct aln_owned_table owned = {0};
    CHECK(aln_ipc_decode(raw.data, raw.len, &payload_schema, &owned) != ALN_OK);
    aln_buf_free(&raw);
    /* On failure aln_ipc_decode frees payload_schema and owned. */
}

void test_differential_reject_636(void) {
    struct aln_frame frame = {0};
    struct aln_schema schema = {0};
    CHECK(frame_schema(kCase636, sizeof kCase636, &frame, &schema));
    struct aln_owned_table owned = {0};
    CHECK(aln_json_decode(&schema, frame.payload, (size_t)frame.payload_len, &owned) !=
          ALN_OK);
    aln_schema_free(&schema);
}
