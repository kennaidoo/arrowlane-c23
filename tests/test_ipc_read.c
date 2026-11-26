#include "test.h"

#include "aln.h"
#include "support.h"

#include <stdio.h>
#include <stdlib.h>

void test_ipc_read_golden(void) {
    FILE *file = fopen("tests/fixtures/fixture3.ipc", "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        return;
    }
    size_t len = 0;
    unsigned char *wire = aln_read_file(file, &len);
    fclose(file);
    CHECK(wire != nullptr);
    if (wire == nullptr) {
        return;
    }

    struct aln_schema schema = {0};
    struct aln_owned_table decoded = {0};
    CHECK(aln_ipc_decode(wire, len, &schema, &decoded) == ALN_OK);
    CHECK(decoded.table.rows == 3);
    for (int index = 0; index < 8; ++index) {
        CHECK(aln_column_digest(&decoded.table.cols[index], 3) ==
              file_digest("tests/fixtures/digests_3.txt", index));
    }
    aln_owned_table_free(&decoded);
    aln_schema_free(&schema);
    free(wire);
}
