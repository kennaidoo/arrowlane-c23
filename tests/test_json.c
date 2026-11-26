#include "test.h"

#include "aln.h"

void test_json_tokens(void) {
    enum aln_json_kind kind = ALN_JSON_END;
    const char *raw = nullptr;
    size_t len = 0;
    double number = 0.0;
    struct aln_json it = {.p = "{\"a\":1,\"b\":[true,null]}", .end = nullptr, .depth = 0};
    it.end = it.p + strlen(it.p);

    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_OBJECT);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_STRING);
    CHECK(len == 1 && raw[0] == 'a');
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_COLON);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_NUMBER);
    CHECK(number == 1.0);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_COMMA);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_STRING);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_COLON);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_ARRAY);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_TRUE);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_COMMA);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_NULL);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_END);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_END);
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_OK);
    CHECK(kind == ALN_JSON_END);
}

void test_json_unescape(void) {
    char out[64];
    size_t len = 0;
    const char *raw = "a\\\"b\\\\c\\u0001";
    CHECK(aln_json_unescape(raw, strlen(raw), out, sizeof out, &len) == ALN_OK);
    CHECK(len == 6);
    CHECK_BYTES(out, "a\"b\\c\x01", 6);
    CHECK(aln_json_unescape("\\u00e9", 6, out, sizeof out, &len) == ALN_OK);
    CHECK(len == 2);
    CHECK_BYTES(out, "\xC3\xA9", 2);
    CHECK(aln_json_unescape("\\ud800", 6, out, sizeof out, &len) == ALN_ERR_BAD_HEADER);
    CHECK(aln_json_unescape("\\q", 2, out, sizeof out, &len) == ALN_ERR_BAD_HEADER);
}
