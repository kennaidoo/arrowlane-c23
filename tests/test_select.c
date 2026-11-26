#include "test.h"

#include "aln.h"

void test_select_known_cases(void) {
    struct aln_decision decision = {0};
    CHECK(aln_select(200000, 13380000, ALN_TOPO_SAME_NETWORK, ALN_POLICY_LATENCY, nullptr,
                     false, &decision) == ALN_OK);
    CHECK(decision.lane == ALN_LANE_IPC);
    CHECK(strcmp(decision.reason, "BEST") == 0);
    CHECK(decision.predicted_bytes == 13380454u);

    CHECK(aln_select(0, 0, ALN_TOPO_SAME_HOST, ALN_POLICY_LATENCY, nullptr, false,
                     &decision) == ALN_OK);
    CHECK(decision.lane == ALN_LANE_JSON);
    CHECK(strcmp(decision.reason, "EMPTY") == 0);

    CHECK(aln_select(1000, 1000, ALN_TOPO_WIDE_AREA, ALN_POLICY_CPU, nullptr, false,
                     &decision) == ALN_OK);
    CHECK(decision.lane != ALN_LANE_SHM);
}

void test_cost_model_digest(void) {
    CHECK(aln_costmodel_sha256_prefix() == 0x334f1b55u);
}
