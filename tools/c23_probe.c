#include <stdbit.h>
#include <stdckdint.h>
#include <stdint.h>
#include <stdio.h>

[[nodiscard]] static int probe(void) { return 1; }
constexpr size_t PREFIX = 38u;
constexpr uint32_t POLY = 0xEDB8'8320u;
enum lane : unsigned char { LANE_JSON = 1, LANE_IPC = 2 };
static_assert(PREFIX == 38u, "prefix is 38 bytes");

int main(void) {
    int sum = 0;
    const bool overflow = ckd_add(&sum, 2, 3);
    const unsigned ones = stdc_count_ones(0xF0u);
    int *null_pointer = nullptr;
    const enum lane chosen = LANE_IPC;
    printf("c=%ld prefix=%zu poly=%u lane=%u ones=%u null=%d overflow=%d probe=%d\n",
           (long)__STDC_VERSION__, PREFIX, (unsigned)POLY, (unsigned)chosen, ones,
           null_pointer == nullptr, overflow, probe());
    return 0;
}
