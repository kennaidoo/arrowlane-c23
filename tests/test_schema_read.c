#include "test.h"

#include "aln.h"

#include <stdio.h>

static void load_schema(const char *path, unsigned char *out, size_t cap, size_t *len) {
    FILE *file = fopen(path, "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        *len = 0;
        return;
    }
    char text[2048];
    const size_t text_len = fread(text, 1, sizeof text, file);
    fclose(file);
    const size_t decoded = aln_base64_decode(text, text_len, out, cap);
    CHECK(decoded > 0);
    *len = decoded;
}

void test_schema_decode_golden(void) {
    unsigned char message[1024];
    size_t message_len = 0;
    load_schema("tests/fixtures/golden3.schema", message, sizeof message, &message_len);
    CHECK(message_len == 480);
    CHECK(message[0] == 0xFFu && message[4] == 0xD8u && message[5] == 0x01u);

    struct aln_schema schema = {0};
    CHECK(aln_schema_decode(message, message_len, &schema) == ALN_OK);
    CHECK(schema.ncols == 8);
    CHECK(strcmp(schema.fields[0].name, "id") == 0);
    CHECK(schema.fields[0].type == ALN_T_I64);
    CHECK(strcmp(schema.fields[1].name, "name") == 0);
    CHECK(schema.fields[1].type == ALN_T_UTF8);
    CHECK(schema.fields[2].type == ALN_T_F64);
    CHECK(schema.fields[3].type == ALN_T_BOOL);
    CHECK(schema.fields[4].type == ALN_T_DATE32);
    CHECK(schema.fields[5].type == ALN_T_DEC128);
    CHECK(schema.fields[5].precision == 9);
    CHECK(schema.fields[5].scale == 2);
    CHECK(schema.fields[6].type == ALN_T_TS_US);
    CHECK(strcmp(schema.fields[6].timezone, "UTC") == 0);
    CHECK(schema.fields[7].type == ALN_T_BINARY);
    aln_schema_free(&schema);
}

void test_schema_decode_rejects(void) {
    struct aln_schema schema = {0};
    const unsigned char junk[16] = {0};
    CHECK(aln_schema_decode(junk, sizeof junk, &schema) == ALN_ERR_SCHEMA);
    CHECK(aln_schema_decode(nullptr, 0, &schema) == ALN_ERR_INVALID);
}
