# C23 feature matrix

Probed 2026-11-26 on the Omarchy host. Both compilers were invoked with
`-std=c23 -Wall -Wextra -Wpedantic -Werror`.

| Feature | gcc 16.2.1 | clang 23.1.5 | Evidence |
|---|---|---|---|
| `nullptr` | PASS | PASS | `c23_probe` prints `null=1` |
| `constexpr` object | PASS | PASS | `PREFIX` and `POLY` compile |
| `[[nodiscard]]` | PASS | PASS | `probe()` compiles with the attribute |
| fixed underlying enum | PASS | PASS | `enum lane : unsigned char` compiles |
| digit separators | PASS | PASS | `0xEDB8'8320u` compiles |
| `static_assert` | PASS | PASS | the prefix assert compiles |
| `<stdckdint.h>` | PASS | PASS | `ckd_add` prints `overflow=0` |
| `<stdbit.h>` | PASS | PASS | `stdc_count_ones(0xF0)` prints `ones=4` |
| `#embed` | PASS | PASS | `embedded=606 first=7b` |
| `__has_embed` | PASS | PASS | the `__STDC_EMBED_FOUND__` guard compiled |
| `__STDC_VERSION__ == 202311L` | PASS | PASS | both print `c=202311` |
| C2y features (named loops, `if` declarations, `_Countof`, case ranges) | NOT USED | NOT USED | WG14 lists C2y as unpublished, draft N3998 dated 2026-10-25 |

The build uses `-std=c23`, not `-std=gnu23`, so a GNU extension cannot slip in.

## 2026-12-06 re-verification

Both gcc and clang compile and run `tools/c23_probe.c` clean under
`-std=c23 -Wall -Wextra -Wpedantic -Werror` on this host, and print
`c=202311 prefix=38 poly=3988292384 lane=2 ones=4 null=1 overflow=0 probe=1`.
The versions in the table above are the ones measured.
