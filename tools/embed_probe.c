#include <stdio.h>

#if !defined(__STDC_EMBED_FOUND__)
#error "this compiler has no C23 #embed"
#elif __has_embed("../tests/fixtures/golden3.payload") != __STDC_EMBED_FOUND__
#error "the fixture is missing or empty"
#else

static const unsigned char kBytes[] = {
#embed "../tests/fixtures/golden3.payload"
};

int main(void) {
    printf("embedded=%zu first=%02x\n", sizeof kBytes, kBytes[0]);
    return 0;
}

#endif
