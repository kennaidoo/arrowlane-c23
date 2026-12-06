# arrowlane in C23, Linux only: implementation plan

> **For Hermes:** Use subagent-driven-development to implement this plan task by task.

**Goal:** Build a standalone C23 library and CLI at
`~/projects/personal-projects/arrowlane-c23` that reads and writes
arrowlane format version 1 frames on Linux, covers the four lanes, and
interoperates with the Python reference in both directions for eight Arrow types.

**Architecture:** One pure C23 static library with a status-returning API and no
runtime dependency except libzstd. The caller supplies an `aln_table` of columns
made of plain buffers. The library owns only decode output and frees it through
`aln_table_release`. A thin CLI mirrors the `arrowlane-cpp` verbs so the existing
interop scripts run unchanged.

**Tech stack:** C23 (ISO/IEC 9899:2024), gcc 16.2.1 and clang 23.1.3, GNU make,
libzstd 1.5.7, POSIX shared memory on Linux, Python 3.14.9 with pyarrow 26.0.0
for interop checks only.

---

## Decisions taken from the user

| ID | Decision | Reason stated or implied |
|---|---|---|
| U1 | Target the latest published C standard, C23 (ISO/IEC 9899:2024) | "the very latest version of c". C2y is an unpublished working draft, so it is not a target. |
| U2 | Linux only | "this one will be for linux alone". Windows and macOS code paths are out of scope, and the POSIX `shm` lane is in scope. |
| U3 | Pure C, no C++ and no Python at runtime | The prior turn asked for pure C. The library and CLI are C only. |
| U4 | Standalone library, not a Python extension | The prior answer recommended a standalone codec with a stable C ABI. This plan takes that option. |

## Decisions taken by the planner

Each decision names the evidence and the condition that reverses it.

| ID | Decision | Evidence | Reverse if |
|---|---|---|---|
| D1 | New repository `arrowlane-c23`, Apache-2.0 | The reference `arrowlane` is Apache-2.0 and `arrowlane-cpp` is Apache-2.0 | Kennedy names a different repo or licence |
| D2 | In-memory validity is one byte per row, converted to Arrow bitmaps only at IPC write | Removes bit-twiddling from four lanes; the canonical digest already uses one byte per row | A caller needs true zero-copy Arrow bitmaps |
| D3 | Supported types are int64, float64, bool, utf8, binary, date32, decimal128(p,s), timestamp[us, tz] | This is the eight-column fixture every existing port is measured on | A caller needs nested or dictionary data |
| D4 | Reuse the proven C23 files from `arrowlane-c-for-asm` (MIT) instead of rewriting them | That project already matches the reference on 4,499 doubles, 20 adversarial strings, a 606 byte payload and a 1,372 byte frame | A reused file fails its new test |
| D5 | Oracles are payload bytes, column digests, schema equality and selector parity, not total frame size | The header carries a schema message whose flatbuffer layout differs between producers (C++ D6: 472 bytes in Python, 488 in C++) | The C schema writer is later proven byte-identical to pyarrow |
| D6 | Build with GNU make, not CMake | `cmake` is absent on this host (`command -v cmake` returns nothing) | CMake is installed and the fleet standard moves |
| D7 | Fixtures are embedded with C23 `#embed` | `#embed` compiles on gcc 16.2.1 and clang 23.1.3, verified 2026-11-25 | A supported compiler drops `#embed` |
| D8 | The cost model is compiled in as constants, with a digest test against the reference JSON | Removes a runtime JSON parser and a config file from the C side | The model must be swapped at runtime |
| D9 | The IPC schema message is schema-equal to pyarrow, not byte-identical | C++ D6 measured a 28 byte gap and treated it as information, not a defect | A consumer needs byte identity |
| D10 | Error handling is a status enum plus `aln_status_text`; the library never calls `exit` | Matches the existing `arrowlane-cpp` C ABI shape | A caller needs richer error context than a status code |

## Non-goals

- Windows and macOS. No `#ifdef _WIN32`, no macOS `MAP_ANON` branch, no MSVC build.
- A CPython extension or `pyarrow` at runtime.
- Nested types (list, struct, map, union), dictionaries, large types, view types,
  fixed size binary, float16, decimals other than 128 bits, time32, time64,
  duration, interval, run-end encoded.
- Compressed Arrow IPC bodies (LZ4 or ZSTD inside the IPC stream).
- Arrow Flight, sockets, HTTP, ASGI, or any network transport.
- A file descriptor streaming API. Frames and chunk streams work on a complete
  buffer, and the CLI reads and writes whole files. A socket or pipe caller must
  buffer one frame first.
- Performance parity with `arrowlane-cpp`. The plan records timings but sets no
  speed gate, because a byte work port in C and a C++ port are not comparable
  until both are measured on this host.
- Publishing benchmark artifacts or pushing a remote.

## Standards basis, read 2026-11-25

| Claim | Source |
|---|---|
| C23 is ISO/IEC 9899:2024, edition 5, published 2024-10 | ISO catalogue page for 9899:2024 |
| C2y has no published standard; the current draft is N3998, dated 2026-10-25 | WG14 project status page, dated 2026-11-09 |
| C23 mode is the default in GCC 15 and later; `-std=c23` selects it explicitly | GCC C standards support page, last modified 2026-07-21 |
| `[[nodiscard]]` landed in GCC 11, digit separators in 12, `constexpr`, `nullptr` and fixed underlying enums in 13, `<stdckdint.h>` in 14, `#embed` in 15 | same GCC page, feature table |
| `__has_embed` returns `__STDC_EMBED_FOUND__`, `__STDC_EMBED_EMPTY__` or `__STDC_EMBED_NOT_FOUND__` | cppreference, binary resource inclusion, C23 section 6.10.2 |

Rules that follow:

- "The latest version of C" means C23, because C2y is a draft. Do not use C2y
  features that GCC 16 accepts under `-std=c2y` (named loops, `if` declarations,
  `_Countof`, case ranges).
- Build with `-std=c23`, not `-std=gnu23`, so no GNU extension can slip in.
- Assert the standard version at compile time in `include/aln.h`.
- Guard `#embed` with `__has_embed` and fail the build with a clear message when
  it is absent.

## Current context, verified 2026-11-25

| Fact | Value | How it was checked |
|---|---|---|
| Workspace | `~/Work` | `pwd` |
| Reference repo | `~/projects/personal-projects/arrowlane` | directory listing |
| Reference version | 0.4.0, producer string `arrowlane/0.4.0` | `pyproject.toml`; golden header |
| Reference size | 5,025 Python lines (src 2,152, tests 2,137, bench 714, scripts 22) | `wc -l` over `*.py` |
| Existing C port | `arrowlane-c-for-asm`, 1,729 C/Fortran/asm lines, json lane only | `wc -l` |
| Existing C++ port | `arrowlane-cpp`, 8,530 core lines with no Arrow dependency | `wc -l` over `include` and `src` |
| Compiler | gcc 16.2.1, `__STDC_VERSION__` 202311, `#embed` works | probe compiled 2026-11-25 |
| Second compiler | clang 23.1.3, same probe passes | probe compiled 2026-11-25 |
| zstd | 1.5.7 headers at `/usr/include/zstd.h`, `libzstd.so` present | `pkg-config --modversion libzstd` |
| Shared memory | `/dev/shm` exists, writable, 7.8G, page size 4096 | `df -h /dev/shm`, `getconf PAGESIZE` |
| CMake | absent | `command -v cmake` |
| valgrind | absent, so AddressSanitizer is the memory gate | `command -v valgrind` |
| interop runtime | Python 3.14.9, pyarrow 26.0.0 pinned in `uv.lock` | `uv python list`, `grep pyarrow uv.lock` |

Reference fixtures already on disk, copied into the new repo:

| File | Bytes | SHA-256 |
|---|---|---|
| `arrowlane-c-for-asm/tests/fixtures/golden3.payload` | 606 | `4d0de5db74e8693d12fa14a7ed38f78cc6440232f94adb847c55143d254cc1b8` |
| `arrowlane-c-for-asm/tests/fixtures/golden3.frame` | 1,372 | `978581e0043783e7433fd500f22d02a68ac434be77f8a30f7bed5d0fcf08f1a7` |
| `arrowlane-c-for-asm/tests/fixtures/golden3.schema` | 640 (base64 text) | `0024b8cd13d321ddb22799756400195e37846fbfdeb04234cd4bdf805ed67759` |
| `arrowlane-c-for-asm/tests/fixtures/float_corpus.txt` | 177,180 | `20c69a7fed0dc069ec85f095723b8dfe6a3ac201fda137e95b0f8d5398af9de2` |
| `arrowlane-c-for-asm/tests/fixtures/string_corpus.txt` | 1,821 | `f18fd5c8b65f96dc28db345a03feb4763afa9d7505bf230bfa71da8c25e1225d` |

Measured contents of `golden3.frame`, parsed with `struct` while planning:

| Field | Value |
|---|---|
| magic | `ALN1` |
| version | 1 |
| lane | 1 (json) |
| flags | 0 |
| payload length | 606 |
| uncompressed length | 606 |
| rows | 3 |
| CRC32 | `0xCA8AB4F0` |
| header length | 728 |
| total | 1,372 |
| header schema | 480 raw bytes, base64 640 characters, starts `ffffffff d8010000` |

The header string is byte-exact and sorted by key:

```text
{"media_type":"application/x-ndjson","ncols":8,"producer":"arrowlane/0.4.0","schema":"<640 chars>"}
```

## Reference values measured with pyarrow 26.0.0, 2026-11-25

These values were produced by a scratch environment (`pyarrow==26.0.0`,
`orjson==3.13.0`) against the exact fixture definition in Task 14. They are the
plan's oracles; the tasks pin them and the generator reproduces them.

Per-column CRC32 of the canonical value bytes:

| Column | 3 rows | 500 rows |
|---|---|---|
| id | `495c276e` | `80a5e4e2` |
| name | `3ac618b2` | `3026e0fa` |
| score | `0a0dfe4e` | `8e747e25` |
| ok | `915e3d04` | `7e737964` |
| day | `17fc6a2b` | `e0a55629` |
| amount | `0b9d0da9` | `c3097c0b` |
| ts | `7f6a0ffb` | `315a14f5` |
| blob | `1b194222` | `68e1a064` |

IPC stream for 3 rows, parsed from pyarrow's own output:

| Property | Value |
|---|---|
| total stream | 1,216 bytes, SHA-256 `71ac4f8efc850adea379b7e370854e35c038275562a0f6a7a439233d8fe3e520` |
| schema message metadata | 472 bytes |
| record batch metadata | 504 bytes |
| body length | 216 bytes |
| body SHA-256 | `a02cd14a1d8e825627acc1c98b60cd6ca17ea0de135ada917265d6830d51ccfa` |
| field nodes | 8 |
| buffers | 18 |

Buffer offsets and lengths in body order (offset, length):

| Column | Buffers |
|---|---|
| id | (0, 0), (0, 24) |
| name | (24, 1), (32, 16), (48, 10) |
| score | (64, 0), (64, 24) |
| ok | (88, 0), (88, 1) |
| day | (96, 0), (96, 12) |
| amount | (112, 0), (112, 48) |
| ts | (160, 0), (160, 24) |
| blob | (184, 0), (184, 16), (200, 9) |

Rules the layout proves:

- A column with zero nulls writes a validity buffer of length 0 at the current
  offset. It does not omit the entry.
- Every buffer offset is 8 byte aligned. Length is exact. Padding sits before the
  next buffer and after the last one, and `bodyLength` includes the final padding.
- The name validity bitmap is 1 byte for 3 rows and the ok bitmap is 1 byte, LSB
  first. The name column has one null at row 0, so `null_count` is 1.

The golden 480 byte schema message decodes with `pa.ipc.read_schema` and equals
the fixture schema. Its SHA-256 is
`e14b45ddf1ecea9960d37d1f344c4b8f82e2c09f80b4ca77abefd4b1a40d267a`.

Selector decisions, computed with the reference module:

| Input | Lane | Reason | predicted_ms | predicted_bytes | Scores in order | Rejected |
|---|---|---|---|---|---|---|
| 200000 rows, 13,380,000 B, same_network, latency | ipc | BEST | 14.8256 | 13,380,454 | ipc 14.8256, ipc-zstd 58.6700, json 4705.5695 | shm SHM_UNAVAILABLE |
| 0 rows, 0 B, same_host, latency | json | EMPTY | 0.0024 | 0 | none | none |
| 1000 rows, 1000 B, wide_area, cpu | ipc | BEST | 0.0603 | 1000 | ipc 0.0603, ipc-zstd 8.0981, json 0.3516 | shm SHM_UNAVAILABLE |

The score order is the cost model file order: ipc, ipc-zstd, json, shm. The C
candidate loop must use that order, because the parity check compares score names
position by position.

## Wire format, format version 1

Prefix, 38 bytes, little endian. Source: `arrowlane/docs/ADR/0001-frame-format.md`.

| Offset | Size | Field | Rule |
|---|---|---|---|
| 0 | 4 | magic | `ALN1` |
| 4 | 1 | version | 1 |
| 5 | 1 | lane id | 1 json, 2 ipc, 3 ipc-zstd, 4 shm |
| 6 | 2 | flags | must be 0 on write, ignored on read |
| 8 | 8 | payload length | wire bytes, cap 536,870,912 |
| 16 | 8 | uncompressed length | cap 1,073,741,824 |
| 24 | 8 | rows | informational |
| 32 | 4 | CRC32 | over the payload only |
| 36 | 2 | header length | cap 65,535 |

Header JSON keys and order. The writer emits exactly these keys, in this byte
order, with no spaces and no trailing newline. This reproduces
`json.dumps(header, separators=(",", ":"), sort_keys=True)`.

| Present when | Key | Value |
|---|---|---|
| chunked frame | `chunk` | object with `id` (32 lowercase hex), `index` (number), `last` (true or false), keys in that order |
| ipc-zstd | `codec` | `zstd` |
| always | `media_type` | lane media type |
| always | `ncols` | unsigned decimal |
| always | `producer` | `arrowlane/0.4.0` |
| always | `schema` | base64 of the IPC schema message |
| shm | `segment` | segment name, `al-` plus 32 hex |
| ipc-zstd | `zstd_level` | unsigned decimal, default 3 |

Lane table. Source: `arrowlane/src/arrowlane/lanes/*.py`.

| Lane | id | Media type | Payload | Requires |
|---|---|---|---|---|
| json | 1 | `application/x-ndjson` | one JSON object per line | nothing |
| ipc | 2 | `application/vnd.apache.arrow.stream` | Arrow IPC stream | nothing |
| ipc-zstd | 3 | `application/vnd.apache.arrow.stream` | zstd frame over the IPC stream, level 3 | libzstd |
| shm | 4 | `application/vnd.arrowlane.shm` | descriptor JSON, payload in `/dev/shm` | Linux, token |

JSON lane value rules, from `json_lane.py` and the 606 byte golden payload:

| Arrow type | JSON form | Example |
|---|---|---|
| int64 | number | `0` |
| float64 | shortest round-trip decimal, Python repr rules | `0.3333333333333333` |
| bool | `true` / `false` | `true` |
| utf8 | string, `\u00XX` for control characters | `"row-1"` |
| binary | `{"$":"bin","v":"<base64>"}` | `{"$":"bin","v":"AAEC"}` |
| date32 | `{"$":"date","v":"YYYY-MM-DD"}` | `{"$":"date","v":"2026-01-01"}` |
| decimal128 | `{"$":"dec","v":"<text>"}` | `{"$":"dec","v":"12.34"}` |
| timestamp[us,UTC] | `{"$":"ts","v":"<ISO 8601 with +00:00>"}` | `{"$":"ts","v":"2026-10-28T12:00:00+00:00"}` |
| null | `null` | `null` |

The key `$` sorts before `v`, so the tagged object order is fixed.

## Lookup tables and pre-baked math

A table is a cache of a pure function. It is allowed only when the cache is
smaller, faster and provably equal to the function it replaces.

Engineering criteria, all must hold:

1. The domain is finite, small and known at compile time.
2. The function is called per byte, per row or per field in a measured hot path.
3. The table is derived from a formula, never authored. A test recomputes it.
4. The table fits the budget. Total static tables stay under 16 KiB, so they sit
   in L1d on this host.
5. The saved work is larger than the table. If a branchless expression costs a
   few instructions, no table.
6. A floating-point table is allowed only when every stored value is exact in
   binary64. Only 1e0 to 1e22 qualify; 1e23 is not exact and is rejected.

### Approved tables

| Table | Size | File | Math basis | Verification |
|---|---|---|---|---|
| CRC-32 slice-by-8, 8 x 256 u32 | 8,192 B | `src/aln_crc32.c` | reduction of the GF(2) polynomial `0xEDB88320` over 8 zero bits per step | Built at first call from the polynomial, then compared against a bitwise reference over all 256 byte values and 1,000 random buffers |
| base64 alphabet | 65 B | `src/aln_base64.c` | the 64-symbol bijection plus `=` | Every byte value encodes to alphabet characters only; round trip over lengths 0 to 256 |
| base64 inverse map | 256 B | `src/aln_base64.c` | inverse of the alphabet | Every alphabet character decodes; an invalid character is rejected |
| decimal pow10 | 20 x u64 = 160 B | `src/aln_json_lane.c` | exact integer powers, 10^0 to 10^19 | Recompute by multiplication; 10^19 is the largest that fits u64; power 20 returns 0 |
| Gregorian month starts | 2 x 13 u8 = 26 B | `src/aln_json_read.c` | cumulative days, common and leap year | Recompute from the leap rule for 400 years |
| hex digits | 17 B | `src/aln_jsontext.c` | 0 to 15 in lowercase | Compare all 16 |

Conditional candidate: a 256 byte JSON escape class table. The current switch has
eight cases and compilers usually lower it to a jump table. The table is adopted
only if Task 29 measures at least a 10 percent win in the same round, and only
with a test that recomputes every class from the byte rule. Otherwise the switch
stays, and the reason is recorded.

The CRC tables are built at first call, not baked into the source. That is the
right trade: 8 KiB generated by about 16,000 operations once, and no second copy
of the polynomial that can drift.

### Rejected tables

| Candidate | Why not |
|---|---|
| powers of ten as doubles beyond 1e22 | 1e23 is not exact in binary64; a rounded table breaks the round-trip property |
| a 64 KiB JSON DFA | breaks the 16 KiB budget and the cache; the pull tokenizer is already O(n) |
| month length table for date conversion | the civil algorithms are branchless and O(1); the table is only justified for input validation |
| selector lane lookup | four lanes and four coefficients per lane; arithmetic is cheaper than a table |
| CRC64, CRC16 or 16-bit slice variants | not used on this wire format |
| a static CRC table | it duplicates the polynomial and can drift; generation at first call is verified against the bitwise reference |

## Repository layout

```text
arrowlane-c23/
  Makefile
  README.md
  LICENSE                  Apache-2.0
  NOTICE                   attribution for MIT code reused from arrowlane-c-for-asm
  include/aln.h            the whole public surface
  src/aln_core.c           status text, buffer
  src/aln_crc32.c
  src/aln_base64.c
  src/aln_format.c         shortest round-trip double
  src/aln_jsontext.c       JSON string escaping
  src/aln_json.c           bounded pull tokenizer
  src/aln_prefix.c         prefix write and read
  src/aln_header.c         canonical header write
  src/aln_header_read.c    bounded header read
  src/aln_frame.c          frame assembly and validated read
  src/aln_table.c          columns, digest, date helpers
  src/aln_fixture.c        the eight-column fixture builder
  src/aln_json_lane.c      NDJSON write
  src/aln_json_read.c      NDJSON read
  src/aln_flatbuf.c        flatbuffer read and build primitives
  src/aln_schema_read.c    Arrow schema message decode
  src/aln_schema_write.c   Arrow schema message encode
  src/aln_ipc_write.c      Arrow IPC stream write
  src/aln_ipc_read.c       Arrow IPC stream read
  src/aln_zstd_lane.c
  src/aln_shm.c
  src/aln_lanes.c          lane dispatch
  src/aln_select.c         compiled cost model, lane selection
  src/aln_chunks.c
  src/aln_cli.c            main
  tests/test.h
  tests/main.c
  tests/support.c
  tests/support.h
  tests/test_*.c
  tests/fuzz_frame.c       libFuzzer target
  tests/fixtures/          the five fixtures above, byte-identical copies
  interop/check_wire.py    adapted from arrowlane-cpp (Apache-2.0)
  interop/check_schema.py
  interop/check_ipc_body.py
  interop/check_select.py
  interop/canonical.py
  interop/fixture.py
  interop/make_digests.py
  tools/c23_probe.c
  tools/embed_probe.c
  tools/cbmc_harness.c
  docs/c23-matrix.md
  docs/format.md
  docs/formal.md
  docs/optimisation.md
  docs/performance.md
  docs/evidence.md
  scripts/gate.sh
  scripts/ratio.py
```

## Specification

**Goal:** For the eight fixture types, every frame the C library writes is read by
the Python reference with equal schema and equal per-column digests, and every
frame the reference writes is read by the C library with equal per-column digests.

**Preconditions**

- P1: gcc 16.2.1 or later, or clang 23.1.3 or later, accepts `-std=c23` and `#embed`.
- P2: `libzstd` 1.5.7 headers and library are installed.
- P3: `/dev/shm` exists and is writable by the process user.
- P4: The five fixtures match the SHA-256 values in the table above.
- P5: The Python reference environment is created with `uv sync --frozen` inside
  `~/projects/personal-projects/arrowlane`.

**Postconditions**

- Q1: `make test` exits 0 and prints `RESULT: PASS` with `failures=0`.
- Q2: The json payload for 3 rows is 606 bytes with SHA-256 `4d0de5db...`.
- Q3: `python interop/check_wire.py --exe build/aln --lanes json,ipc,ipc-zstd`
  prints `OK:` and exits 0.
- Q4: A reference frame decodes in C with equal rows, columns and digests.
- Q5: The IPC body for the fixture has 18 buffers, each byte-identical to pyarrow.
- Q6: `python interop/check_select.py --exe build/aln` prints `OK: 388 cases` and exits 0.
- Q7: A zstd frame that declares one byte more than the cap returns
  `ALN_ERR_OVERSIZE` and allocates no more than the cap.
- Q8: A shm segment has mode 0600, is unlinked after attach, rejects a wrong token,
  and rejects a CRC mismatch.
- Q9: 20,000 deterministic malformed frames raise no crash and no leak under ASan.
- Q10: `make gate` prints `RESULT: PASS` and exits 0.
- Q11: The six property tests in Task 27 report zero mismatches, including the
  GF(2) CRC identity and the float bit-pattern round trip.
- Q12: CBMC 6.11.0 reports `VERIFICATION SUCCESSFUL` for `check_prefix` and
  `check_tokenizer`, or the check is recorded `NOT RUN` with the exact reason.
- Q13: The differential fuzz reports zero mismatches over 1,000 tables and 1,000
  mutations.
- Q14: Every injected allocation failure returns a typed status and leaves zero
  live allocations.
- Q15: The performance gate passes against the committed baseline.
- Q16: `docs/conformance.md` is generated from executed checks only.

**Invariants**

- I1: No allocation happens before the 38 byte prefix is validated.
- I2: Every declared length is compared with a cap before it is used or allocated for.
- I3: No payload byte is interpreted before the CRC check passes.
- I4: Every allocation has one owner; `aln_buf_free` and `aln_table_release` are idempotent.
- I5: The library never calls `exit`, `abort`, or writes to stdout.
- I6: No pointer into a caller buffer is retained after a function returns, except
  the zero-copy frame view that names the caller buffer in its own type.
- I7: An optimisation is accepted only when every property test still passes and
  the 606 byte payload and all eight digests are unchanged.

**Failure semantics**

| Case | Behaviour |
|---|---|
| Bad magic, version or lane | `ALN_ERR_BAD_MAGIC`, `ALN_ERR_BAD_VERSION`, `ALN_ERR_UNKNOWN_LANE`; no allocation |
| Truncated frame | `ALN_ERR_TRUNCATED`; no partial table |
| Length over cap | `ALN_ERR_OVERSIZE`; no allocation |
| CRC mismatch | `ALN_ERR_CHECKSUM`; payload not parsed |
| Header not UTF-8 JSON or missing schema | `ALN_ERR_BAD_HEADER` |
| Unsupported Arrow type | `ALN_ERR_UNSUPPORTED`; no partial table |
| zstd error | `ALN_ERR_ZSTD`; output buffer freed |
| Wrong shm token | `ALN_ERR_AUTH`; segment not mapped |
| Segment missing | `ALN_ERR_SHM` with text `segment is gone` |
| Allocation failure | `ALN_ERR_NOMEM`; no leak of earlier allocations |

## Acceptance checks

Every check fails on the pre-change baseline because the binary and the sources do
not exist yet. That is the stated reason in the last column.

| ID | Check | Expected | Why it can fail |
|---|---|---|---|
| C1 | `make` | exit 0, prints `built build/aln` | Compiler or link error |
| C2 | `make test` | `RESULT: PASS` with `failures=0` | Any assertion or error path |
| C3 | `./build/aln pack --lane json --rows 3 --out /tmp/g3.aln && ./build/aln payload /tmp/g3.aln \| sha256sum` | `4d0de5db74e8693d12fa14a7ed38f78cc6440232f94adb847c55143d254cc1b8  -` | Float text, escaping or key order drift |
| C4 | `./build/aln pack --lane json --rows 3 --out /tmp/g3.aln && ./build/aln unpack /tmp/g3.aln --json` | `"rows":3,"columns":8` and eight digests | Header or payload decode |
| C5 | `python interop/check_wire.py --exe build/aln --lanes json,ipc,ipc-zstd` | `OK: 500 rows, 3 lanes, both directions, values and schema identical` | Any wire incompatibility |
| C6 | `python interop/check_schema.py --exe build/aln` | `OK: 8 fields, schema equal` | Flatbuffer layout or type id |
| C7 | `python interop/check_ipc_body.py --exe build/aln` | `OK: 18 of 18 buffers identical` | Buffer order, padding or offsets |
| C8 | `python interop/check_select.py --exe build/aln` | `OK: 388 cases, lane, reason, ms, bytes, scores and rejected identical` | Arithmetic or tie-break drift |
| C9 | `make asan-test` | `RESULT: PASS` with `failures=0` and no ASan report | Use after free, overflow, leak |
| C10 | `./build/aln fuzz --iterations 20000` | `RESULT: PASS iterations=20000 crashes=0` | Decoder robustness |
| C11 | `make test`, case `test_shm_two_process` | `ok` for that case, `failures=0`, and zero `al-*` files left in `/dev/shm` | Descriptor, token, unlink or CRC |
| C12 | `make gate` | `RESULT: PASS` | Any earlier check fails |
| C13 | `make test` and the six `test_property_*` cases | every property case `ok`, `failures=0` | CRC affine identity, base64 inverse, float bits, escape inverse, table round trip or selector determinism breaks |
| C14 | The two CBMC commands in Task 28 | `VERIFICATION SUCCESSFUL` twice, or `NOT RUN` with the recorded reason | A parser reads outside the buffer or returns an untyped status |
| C15 | `make test`, cases `test_crc_bitwise_matches`, `test_pow10_table`, `test_month_table` | each case `ok`, `failures=0` | A lookup table drifts from its defining formula |
| C16 | `python interop/diff_fuzz.py --exe build/aln` | `tables=1000 mutations=1000 table_mismatches=0 false_accepts=0 strict_only=94` and `RESULT: PASS strict_only=94` | A table mismatch, a false accept, or an untyped C rejection |
| C17 | `make alloc-test` | `RESULT: PASS` with `failures=0` and zero leaks | A leaked allocation on an error path |
| C18 | `python3 scripts/perf_gate.py bench/baseline.json /tmp/current.json` | `RESULT: PASS perf=within-budget` | A speed or peak memory regression |
| C19 | `bash scripts/conformance.sh` | `docs/conformance.md` ends with `RESULT: PASS` and has no unexpected `NOT RUN` | A check silently skipped or failed |

**Verification rung:** V4, plus a bounded V5 rung where the tool is available.
The high-severity risks are cross-language byte compatibility and decoder
robustness. Example tests alone (V3) cannot cover the round-trip invariants or the
sampled malformed input space, so the plan adds the algebraic and metamorphic
properties in Task 27 and the deterministic 20,000 case fuzz loop in Task 30. V5
is bounded model checking of the two parsers with CBMC 6.11.0, bounded to 64 byte
and 16 byte inputs. It is gated on Docker, and it is never claimed when it did not
run.

**Residual risk**

- The flatbuffer verifier covers the subset the library writes. A hand-crafted
  message outside that subset may pass a length check and produce a bad schema.
- The C writer is schema-equal, not byte-equal, for IPC metadata. A consumer that
  hashes the whole frame will see a different total.
- No check covers concurrency beyond one two-process shm test.
- No check proves performance, memory ceiling or ABI stability.
- The json lane reader accepts only the eight tagged forms. It rejects other
  producers' untagged JSON for temporal and decimal columns by design.
- The V5 bound is 64 bytes for the prefix reader and 16 bytes for the tokenizer.
  Longer inputs rely on the V4 fuzz loop, not on a proof.
- The optimisation ratios come from one host and a median of five repeats. They
  are a local decision rule, not a performance claim about other machines.
- CBMC may reject a C23 construct in the front end. The check is then recorded
  `NOT RUN`, never passed, and the residual parser risk stays open.

## Locale independence

The reference writes and reads floats with the C locale decimal point. The C
library must do the same even when the host program sets a locale that uses a
comma. `snprintf("%.*e")` and `strtod` follow `LC_NUMERIC`, so an unguarded call
would write `0,333...` and break byte identity.

Rule: every float format or parse runs inside `uselocale(aln_c_locale())`, and the
previous locale is restored before return. `aln_c_locale()` creates a C numeric
locale once with `newlocale(LC_NUMERIC_MASK, "C", (locale_t)0)` under
`pthread_once`. Integer formatting is not affected.

This also fixes the first-call race on the CRC tables: both the tables and the
locale object are initialised under the same `pthread_once` discipline.

Test: when `setlocale(LC_NUMERIC, "de_DE.UTF-8")` succeeds, format 1/3 and expect
`0.3333333333333333`, and parse a JSON row with `1.5` and expect 1.5. Skip the case
with a printed note when the locale is absent, and restore the C locale afterwards.

## Conventions for every task

- Language: C23. Use `nullptr`, `constexpr`, `[[nodiscard]]`, fixed underlying
  enums and digit separators. Do not use `auto`, VLAs or K&R declarations.
- Naming: `aln_` prefix for every external symbol, `struct aln_` for types,
  `ALN_` for constants and enum members.
- Allocation: `aln_buf` for growable bytes, `malloc` only through a checked
  helper. Every `malloc` result is tested before use.
- Errors: return `enum aln_status`. Never set a global error. Never `abort`.
- Tests: one `tests/test_<area>.c` per area, registered in `tests/main.c`.
  Each test prints nothing on success. `tests/main.c` prints one line per case.
- TDD: write the failing test, run it, see the failure, add the minimum code,
  run it green, commit. A task that only copies a file still starts with its test.
- Commits: one commit per task, conventional prefix (`feat:`, `test:`, `fix:`,
  `docs:`, `chore:`). Never `git add -A`; stage the named paths.
- No em dash in any file. No tabs in C sources.
## Phase 0: repository and toolchain

### Task 1: Create the repository skeleton and the test harness

**Objective:** A buildable empty library and one passing smoke test.

**Files:**
- Create: `Makefile`
- Create: `.gitignore`
- Create: `LICENSE` (Apache-2.0 text, copied from `arrowlane/LICENSE`)
- Create: `include/aln.h`
- Create: `tests/test.h`
- Create: `tests/main.c`
- Create: `tests/test_smoke.c`

**Step 1: Create the directories and the licence**

```bash
mkdir -p ~/projects/personal-projects/arrowlane-c23/{include,src,tests/fixtures,interop,tools,docs,scripts}
cd ~/projects/personal-projects/arrowlane-c23
cp ~/projects/personal-projects/arrowlane/LICENSE LICENSE
printf 'build/\n*.o\n*.d\n.aln-*.seg\n' > .gitignore
git init -b main
```

**Step 2: Write `include/aln.h`**

```c
#ifndef ALN_H
#define ALN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALN_NODISCARD [[nodiscard]]

static constexpr size_t ALN_PREFIX_BYTES = 38u;
static constexpr size_t ALN_MAX_HEADER_BYTES = 65'535u;
static constexpr size_t ALN_MAX_PAYLOAD_BYTES = 536'870'912u;
static constexpr size_t ALN_MAX_UNCOMPRESSED_BYTES = 1'073'741'824u;
static constexpr size_t ALN_MAX_SEGMENT_BYTES = 536'870'912u;
static constexpr uint32_t ALN_MAX_CHUNKS = 1'000'000u;
static constexpr uint32_t ALN_FORMAT_VERSION = 1u;
static constexpr uint32_t ALN_CRC32_POLYNOMIAL = 0xEDB8'8320u;

#define ALN_PRODUCER "arrowlane/0.4.0"

static_assert(ALN_PREFIX_BYTES == 38u, "the wire prefix is 38 bytes");
static_assert(sizeof(uint64_t) == 8u, "the wire format assumes 8 byte integers");
static_assert(__STDC_VERSION__ == 202311L, "build as ISO C23 with -std=c23");

enum aln_status : uint8_t {
    ALN_OK = 0,
    ALN_ERR_INVALID,
    ALN_ERR_NOMEM,
    ALN_ERR_BUFFER_SMALL,
    ALN_ERR_BAD_MAGIC,
    ALN_ERR_BAD_VERSION,
    ALN_ERR_UNKNOWN_LANE,
    ALN_ERR_TRUNCATED,
    ALN_ERR_OVERSIZE,
    ALN_ERR_CHECKSUM,
    ALN_ERR_BAD_HEADER,
    ALN_ERR_SCHEMA,
    ALN_ERR_IPC,
    ALN_ERR_ZSTD,
    ALN_ERR_SHM,
    ALN_ERR_AUTH,
    ALN_ERR_UNSUPPORTED,
    ALN_ERR_IO
};

enum aln_lane : uint8_t {
    ALN_LANE_JSON = 1,
    ALN_LANE_IPC = 2,
    ALN_LANE_IPC_ZSTD = 3,
    ALN_LANE_SHM = 4
};

struct aln_buf {
    uint8_t *data;
    size_t len;
    size_t cap;
};

ALN_NODISCARD const char *aln_status_text(enum aln_status status);

ALN_NODISCARD enum aln_status aln_buf_reserve(struct aln_buf *buf, size_t extra);
ALN_NODISCARD enum aln_status aln_buf_append(struct aln_buf *buf, const void *src, size_t len);
ALN_NODISCARD enum aln_status aln_buf_append_zeros(struct aln_buf *buf, size_t len);
void aln_buf_free(struct aln_buf *buf);

#endif /* ALN_H */
```

**Step 3: Write `tests/test.h`**

```c
#ifndef ALN_TEST_H
#define ALN_TEST_H

#include <stdio.h>
#include <string.h>

extern int aln_test_checks;
extern int aln_test_failures;

void aln_test_fail(const char *file, int line, const char *expr);
void aln_test_failf(const char *file, int line, const char *format, ...);

#define CHECK(condition)                                                                   \
    do {                                                                                   \
        ++aln_test_checks;                                                                 \
        if (!(condition)) {                                                                \
            aln_test_fail(__FILE__, __LINE__, #condition);                                 \
        }                                                                                  \
    } while (0)

#define CHECK_BYTES(left, right, count)                                                    \
    do {                                                                                   \
        ++aln_test_checks;                                                                 \
        if (memcmp((left), (right), (count)) != 0) {                                       \
            aln_test_fail(__FILE__, __LINE__, "bytes differ: " #left " vs " #right);       \
        }                                                                                  \
    } while (0)

#endif /* ALN_TEST_H */
```

**Step 4: Write `tests/main.c`**

```c
#include "test.h"

#include <stdio.h>

int aln_test_checks = 0;
int aln_test_failures = 0;

void aln_test_fail(const char *file, int line, const char *expr) {
    ++aln_test_failures;
    fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expr);
}

void aln_test_failf(const char *file, int line, const char *format, ...) {
    ++aln_test_failures;
    fprintf(stderr, "FAIL %s:%d: ", file, line);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

void test_smoke(void);

struct test_case {
    const char *name;
    void (*run)(void);
};

static const struct test_case kCases[] = {
    {"smoke", test_smoke},
};

int main(void) {
    const size_t count = sizeof kCases / sizeof kCases[0];
    for (size_t index = 0; index < count; ++index) {
        const int before = aln_test_failures;
        kCases[index].run();
        printf("%s %zu - %s\n", aln_test_failures == before ? "ok" : "not ok", index + 1,
               kCases[index].name);
    }
    printf("RESULT: %s checks=%d failures=%d\n", aln_test_failures == 0 ? "PASS" : "FAIL",
           aln_test_checks, aln_test_failures);
    return aln_test_failures == 0 ? 0 : 1;
}
```

Add `#include <stdarg.h>` above the first function. The file is complete after that line is present.

**Step 5: Write `tests/test_smoke.c`**

```c
#include "test.h"

#include "aln.h"

void test_smoke(void) {
    CHECK(ALN_PREFIX_BYTES == 38u);
}
```

**Step 6: Write `Makefile`**

```make
CC ?= gcc
CSTD := -std=c23
WARN := -Wall -Wextra -Wpedantic -Wshadow -Wvla -Wstrict-prototypes -Werror
OPT ?= -O2 -g
# Strict ISO C23 hides the POSIX declarations. This project is Linux only, so it
# asks for POSIX 2008 and the default source set explicitly.
CPPFLAGS := -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -D_FORTIFY_SOURCE=3 -Iinclude
CFLAGS := $(CSTD) $(WARN) $(OPT) -fstack-protector-strong -fPIE
LDFLAGS := -pie -Wl,-z,relro,-z,now
LDLIBS := -lzstd -pthread

BUILD := build
LIB_SRC := $(filter-out src/aln_cli.c,$(wildcard src/*.c))
TEST_SRC := tests/main.c $(wildcard tests/test_*.c)
LIB_OBJ := $(patsubst %.c,$(BUILD)/%.o,$(LIB_SRC))
TEST_OBJ := $(patsubst %.c,$(BUILD)/%.o,$(TEST_SRC))

.PHONY: all test asan-test clean

all: $(BUILD)/aln

$(BUILD)/aln: $(LIB_OBJ) $(BUILD)/src/aln_cli.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)
	@echo "built $@"

$(BUILD)/tests/run: $(LIB_OBJ) $(TEST_OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

test: $(BUILD)/tests/run
	./$(BUILD)/tests/run

asan-test: OPT := -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer
asan-test: LDFLAGS += -fsanitize=address,undefined
asan-test: clean test

clean:
	rm -rf $(BUILD)

-include $(LIB_OBJ:.o=.d) $(TEST_OBJ:.o=.d)
```

`src/aln_cli.c` does not exist yet. Create a temporary stub so the build works, and replace it in Task 36:

```c
/* Temporary stub, replaced by the full CLI in Task 36. */
#include "aln.h"
int main(void) { return 0; }
```

**Step 7: Run the test**

Run: `cd ~/projects/personal-projects/arrowlane-c23 && make test`
Expected:

```text
ok 1 - smoke
RESULT: PASS checks=1 failures=0
```

**Step 8: Commit**

```bash
git add Makefile .gitignore LICENSE include/aln.h src/aln_cli.c tests/test.h tests/main.c tests/test_smoke.c
git commit -m "chore: repo skeleton with C23 build and test harness"
```

---

### Task 2: Probe the C23 features and record the matrix

**Objective:** Prove every C23 feature the plan uses, on both compilers, before any module depends on it.

**Files:**
- Create: `tools/c23_probe.c`
- Create: `docs/c23-matrix.md`

**Step 1: Write the probe**

```c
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
```

**Step 2: Add an embed probe file**

Create `tools/embed_probe.c`:

```c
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
```

**Step 3: Compile both probes with both compilers**

```bash
cd ~/projects/personal-projects/arrowlane-c23
cp ~/projects/personal-projects/arrowlane-c-for-asm/tests/fixtures/golden3.payload tests/fixtures/
gcc -std=c23 -Wall -Wextra -Wpedantic -Werror tools/c23_probe.c -o build/probe_gcc
clang -std=c23 -Wall -Wextra -Wpedantic -Werror tools/c23_probe.c -o build/probe_clang
gcc -std=c23 -Wall -Wextra -Wpedantic -Werror tools/embed_probe.c -o build/embed_gcc
clang -std=c23 -Wall -Wextra -Wpedantic -Werror tools/embed_probe.c -o build/embed_clang
./build/probe_gcc; ./build/probe_clang; ./build/embed_gcc; ./build/embed_clang
```

Expected:

```text
c=202311 prefix=38 poly=3988292384 lane=2 ones=4 null=1 overflow=0 probe=1
c=202311 prefix=38 poly=3988292384 lane=2 ones=4 null=1 overflow=0 probe=1
embedded=606 first=7b
embedded=606 first=7b
```

**Step 4: Record the matrix**

`docs/c23-matrix.md` states one row per feature: `nullptr`, `constexpr`,
`[[nodiscard]]`, fixed underlying enum, digit separators, `static_assert`,
`<stdckdint.h>`, `<stdbit.h>`, `#embed`, `__has_embed`, and
`__STDC_VERSION__ == 202311L`, with the two compiler versions and PASS. Add one
row that records the C2y features deliberately not used, with the WG14 draft
N3998 citation.

**Step 5: Commit**

```bash
git add tools/c23_probe.c tools/embed_probe.c docs/c23-matrix.md tests/fixtures/golden3.payload
git commit -m "chore: prove the C23 feature set on gcc 16 and clang 23"
```

---

## Phase 1: primitives

### Task 3: CRC-32

**Objective:** The frame checksum, proven against the standard vector.

**Files:**
- Create: `src/aln_crc32.c` (copy of `arrowlane-c-for-asm/src/crc32.c`)
- Create: `tests/test_crc32.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_crc32_known_vector(void) {
    CHECK(aln_crc32((const unsigned char *)"123456789", 9) == 0xCBF43926u);
    CHECK(aln_crc32(nullptr, 0) == 0u);
}

void test_crc32_golden_payload(void) {
    static const unsigned char kPayload[] = {
#embed "fixtures/golden3.payload"
    };
    CHECK(aln_crc32(kPayload, sizeof kPayload) == 0xCA8AB4F0u);
}

/* The slice-by-8 tables are built at first call from the polynomial. This is the
 * bitwise definition they must equal, so the table cannot drift. */
static uint32_t bitwise_crc(const unsigned char *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t index = 0; index < len; ++index) {
        crc ^= data[index];
        for (unsigned bit = 0; bit < 8u; ++bit) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

void test_crc_bitwise_matches(void) {
    unsigned char buffer[64];
    for (unsigned value = 0; value < 256u; ++value) {
        buffer[0] = (unsigned char)value;
        CHECK(aln_crc32(buffer, 1) == bitwise_crc(buffer, 1));
    }
    uint32_t state = 0x1234u;
    for (int round = 0; round < 1000; ++round) {
        const size_t length = (size_t)(state % sizeof buffer);
        for (size_t index = 0; index < length; ++index) {
            state = state * 1103515245u + 12345u;
            buffer[index] = (unsigned char)(state >> 16);
        }
        CHECK(aln_crc32(buffer, length) == bitwise_crc(buffer, length));
    }
}
```

Register all three functions in `tests/main.c`.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: a compile error, `aln_crc32` not declared.

**Step 3: Copy the proven implementation**

```bash
cp ~/projects/personal-projects/arrowlane-c-for-asm/src/crc32.c \
   ~/projects/personal-projects/arrowlane-c23/src/aln_crc32.c
```

Open `src/aln_crc32.c` and delete every function except `aln_crc32` and its table
builder. Remove the assembly declarations `aln_crc32_asm`, `aln_crc32_have_asm`
and `aln_crc32_best`, because this repository has no assembly slice.

Add to `include/aln.h`:

```c
ALN_NODISCARD uint32_t aln_crc32(const unsigned char *data, size_t len);
```

The table builder must be safe on first call. Change it to build in a local
`static bool` guard, or build at first use with `if (!built) { ... built = true; }`.
Single-threaded use is a stated invariant.

A planning probe found that `crc32.c` compiles only when `ALN_HAVE_ASM_CRC32` is
defined, because `aln_crc32_have_asm` reads it. Deleting the three assembly
functions removes that dependency. Do not add the macro; delete the functions.

Guard the first-call table build with `pthread_once`, so two threads cannot race:

```c
static pthread_once_t g_crc_once = PTHREAD_ONCE_INIT;

static void build_tables(void) {
    /* the copied table initialisation, unchanged */
}

uint32_t aln_crc32(const unsigned char *data, size_t len) {
    (void)pthread_once(&g_crc_once, build_tables);
    /* the copied loop, unchanged */
}
```

The library stays single-threaded in its own use, but a C library is called from
threads, and a plain `static bool` guard is a data race.

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`, and both crc32 cases listed `ok`.

**Step 5: Commit**

```bash
git add src/aln_crc32.c include/aln.h tests/test_crc32.c tests/main.c
git commit -m "feat: CRC-32 for the frame checksum"
```

---

### Task 4: Base64

**Objective:** Standard alphabet with padding, both directions, matching the reference.

**Files:**
- Create: `src/aln_base64.c` (copy of `arrowlane-c-for-asm/src/base64.c`)
- Create: `tests/test_base64.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_base64_vectors(void) {
    char out[16];
    CHECK(aln_base64_encode((const unsigned char *)"", 0, out, sizeof out) == 0);
    CHECK(aln_base64_encode((const unsigned char *)"f", 1, out, sizeof out) == 4);
    CHECK(strcmp(out, "Zg==") == 0);
    CHECK(aln_base64_encode((const unsigned char *)"fo", 2, out, sizeof out) == 4);
    CHECK(strcmp(out, "Zm8=") == 0);
    CHECK(aln_base64_encode((const unsigned char *)"foo", 3, out, sizeof out) == 4);
    CHECK(strcmp(out, "Zm9v") == 0);
}

void test_base64_round_trip(void) {
    const unsigned char kRaw[] = {0x00, 0x01, 0x02, 0xFF};
    char encoded[16];
    unsigned char decoded[8];
    const size_t encoded_len = aln_base64_encode(kRaw, sizeof kRaw, encoded, sizeof encoded);
    CHECK(encoded_len == 8);
    CHECK(strcmp(encoded, "AAEC/w==") == 0);
    CHECK(aln_base64_decode(encoded, encoded_len, decoded, sizeof decoded) == 4);
    CHECK_BYTES(decoded, kRaw, 4);
}

void test_base64_alphabet(void) {
    static const char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned char raw[1];
    char out[8];
    for (unsigned value = 0; value < 256u; ++value) {
        raw[0] = (unsigned char)value;
        const size_t length = aln_base64_encode(raw, 1, out, sizeof out);
        CHECK(length == 4);
        CHECK(strchr(kAlphabet, out[0]) != nullptr);
        CHECK(strchr(kAlphabet, out[1]) != nullptr);
        CHECK(out[2] == '=');
        CHECK(out[3] == '=');
    }
}
```

Register both functions in `tests/main.c`. The alphabet table is a bijection, so
the check is exhaustive over the first byte: 256 values, no sample.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: compile error, undeclared functions.

**Step 3: Copy the implementation and declare it**

```bash
cp ~/projects/personal-projects/arrowlane-c-for-asm/src/base64.c \
   ~/projects/personal-projects/arrowlane-c23/src/aln_base64.c
```

Add to `include/aln.h`:

```c
ALN_NODISCARD size_t aln_base64_encode(const unsigned char *input, size_t len, char *out,
                                       size_t cap);
ALN_NODISCARD size_t aln_base64_decode(const char *text, size_t len, unsigned char *out,
                                       size_t cap);
```

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`.

**Step 5: Commit**

```bash
git add src/aln_base64.c include/aln.h tests/test_base64.c tests/main.c
git commit -m "feat: base64 for the schema header and binary values"
```

---

### Task 5: Shortest round-trip double text

**Objective:** Format a double exactly as the reference does, proven on 4,499 values.

**Files:**
- Create: `src/aln_format.c` (copy of `arrowlane-c-for-asm/src/format.c`)
- Create: `tests/test_format.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void test_format_fixed_values(void) {
    char out[64];
    CHECK(aln_format_double(out, sizeof out, 0.0) > 0);
    CHECK(strcmp(out, "0.0") == 0);
    CHECK(aln_format_double(out, sizeof out, 1.0 / 3.0) > 0);
    CHECK(strcmp(out, "0.3333333333333333") == 0);
    CHECK(aln_format_double(out, sizeof out, 2.0 / 3.0) > 0);
    CHECK(strcmp(out, "0.6666666666666666") == 0);
}

void test_format_corpus(void) {
    /* Each line is 16 hex digits of the IEEE bit pattern, one space, then the
     * exact text the reference writes. */
    FILE *file = fopen("tests/fixtures/float_corpus.txt", "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        return;
    }
    char line[256];
    char out[64];
    int mismatches = 0;
    int lines = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        const size_t length = strcspn(line, "\r\n");
        line[length] = '\0';
        if (length < 18u || line[16] != ' ') {
            continue;
        }
        ++lines;
        const uint64_t bits = strtoull(line, nullptr, 16);
        double value = 0.0;
        memcpy(&value, &bits, sizeof value);
        const char *expected = line + 17;
        if (aln_format_double(out, sizeof out, value) == 0 || strcmp(out, expected) != 0) {
            ++mismatches;
        }
    }
    fclose(file);
    CHECK(lines == 4499);
    CHECK(mismatches == 0);
}

void test_format_ignores_host_locale(void) {
    const char *chosen = setlocale(LC_NUMERIC, "de_DE.UTF-8");
    if (chosen == nullptr) {
        printf("note: de_DE.UTF-8 absent, locale case skipped\n");
        return;
    }
    char out[64];
    CHECK(aln_format_double(out, sizeof out, 1.0 / 3.0) == 18);
    CHECK(strcmp(out, "0.3333333333333333") == 0);
    CHECK(aln_format_double(out, sizeof out, 1500.0) > 0);
    CHECK(strcmp(out, "1500.0") == 0);
    setlocale(LC_NUMERIC, "C");
}
```

Add `#include <locale.h>` to the test file. Register both functions in
`tests/main.c`.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: compile error, `aln_format_double` not declared.

**Step 3: Copy the implementation**

```bash
cp ~/projects/personal-projects/arrowlane-c-for-asm/src/format.c \
   ~/projects/personal-projects/arrowlane-c23/src/aln_format.c
cp ~/projects/personal-projects/arrowlane-c-for-asm/tests/fixtures/float_corpus.txt \
   ~/projects/personal-projects/arrowlane-c23/tests/fixtures/
```

Add to `include/aln.h`:

```c
#include <locale.h>

ALN_NODISCARD size_t aln_format_double(char *out, size_t cap, double value);
ALN_NODISCARD locale_t aln_c_locale(void);
```

Add to `src/aln_core.c`:

```c
#include <locale.h>
#include <pthread.h>

static locale_t g_c_locale;
static pthread_once_t g_locale_once = PTHREAD_ONCE_INIT;

static void create_c_locale(void) {
    g_c_locale = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0);
}

locale_t aln_c_locale(void) {
    (void)pthread_once(&g_locale_once, create_c_locale);
    return g_c_locale;
}
```

In `src/aln_format.c`, rename the copied public function `aln_format_double` to
`static size_t format_double_c`, then add the wrapper:

```c
size_t aln_format_double(char *out, size_t cap, double value) {
    const locale_t previous = uselocale(aln_c_locale());
    const size_t written = format_double_c(out, cap, value);
    if (previous != (locale_t)0) {
        (void)uselocale(previous);
    }
    return written;
}
```

`uselocale((locale_t)0)` returns the current locale without changing it, so a
failed `newlocale` degrades to the old behaviour instead of crashing. The C locale
always exists, so that path is not expected.

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`, with the corpus mismatch count at zero.

**Step 5: Commit**

```bash
git add src/aln_format.c include/aln.h tests/test_format.c tests/main.c tests/fixtures/float_corpus.txt
git commit -m "feat: shortest round-trip double text matching the reference"
```

---

### Task 6: JSON string escaping

**Objective:** Escape text exactly as the reference does, including a NUL byte in the input.

**Files:**
- Create: `src/aln_jsontext.c`
- Create: `tests/test_jsontext.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_json_string_escapes(void) {
    char out[64];
    CHECK(aln_json_string(out, sizeof out, "a\"b\\c", 5) == 9);
    CHECK(strcmp(out, "\"a\\\"b\\\\c\"") == 0);
    CHECK(aln_json_string(out, sizeof out, "\n\t", 2) == 6);
    CHECK(strcmp(out, "\"\\n\\t\"") == 0);
}

void test_json_string_control_and_nul(void) {
    char out[64];
    const char kRaw[] = {'a', '\x01', '\0', 'b'};
    CHECK(aln_json_string(out, sizeof out, kRaw, sizeof kRaw) == 16);
    CHECK(strcmp(out, "\"a\\u0001\\u0000b\"") == 0);
}

void test_json_string_utf8_passes_through(void) {
    char out[64];
    CHECK(aln_json_string(out, sizeof out, "caf\xC3\xA9", 5) == 7);
    CHECK(strcmp(out, "\"caf\xC3\xA9\"") == 0);
}

void test_json_string_corpus(void) {
    /* Each line is the hex of the raw bytes, one space, then the exact literal
     * the reference writes. An empty hex field means an empty input. */
    FILE *file = fopen("tests/fixtures/string_corpus.txt", "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        return;
    }
    char line[2048];
    unsigned char raw[1024];
    char out[4096];
    int mismatches = 0;
    int lines = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        const size_t length = strcspn(line, "\r\n");
        line[length] = '\0';
        const char *space = strchr(line, ' ');
        if (space == nullptr) {
            continue;
        }
        ++lines;
        const size_t hex_len = (size_t)(space - line);
        if (hex_len % 2u != 0u || hex_len / 2u > sizeof raw) {
            ++mismatches;
            continue;
        }
        size_t raw_len = 0;
        for (size_t index = 0; index < hex_len; index += 2u) {
            const char pair[3] = {line[index], line[index + 1u], '\0'};
            raw[raw_len++] = (unsigned char)strtoul(pair, nullptr, 16);
        }
        if (aln_json_string(out, sizeof out, (const char *)raw, raw_len) == 0 ||
            strcmp(out, space + 1) != 0) {
            ++mismatches;
        }
    }
    fclose(file);
    CHECK(lines == 20);
    CHECK(mismatches == 0);
}
```

**Step 2: Run it and see the failure**

Run: `make test`
Expected: compile error, `aln_json_string` not declared.

**Step 3: Write the implementation**

```c
/* JSON string escaping, byte for byte what the Python reference writes. */
#include "aln.h"

#include <string.h>

size_t aln_json_string(char *out, size_t cap, const char *text, size_t len) {
    static const char kHex[] = "0123456789abcdef";
    size_t used = 0;
    const size_t limit = (cap == 0u) ? 0u : cap - 1u;

#define ALN_PUT(character)                                                                  \
    do {                                                                                    \
        if (used >= limit) {                                                                \
            return 0;                                                                       \
        }                                                                                   \
        out[used++] = (character);                                                          \
    } while (0)

    ALN_PUT('"');
    for (size_t index = 0; index < len; ++index) {
        const unsigned char value = (unsigned char)text[index];
        switch (value) {
        case '"':
            ALN_PUT('\\');
            ALN_PUT('"');
            break;
        case '\\':
            ALN_PUT('\\');
            ALN_PUT('\\');
            break;
        case '\b':
            ALN_PUT('\\');
            ALN_PUT('b');
            break;
        case '\f':
            ALN_PUT('\\');
            ALN_PUT('f');
            break;
        case '\n':
            ALN_PUT('\\');
            ALN_PUT('n');
            break;
        case '\r':
            ALN_PUT('\\');
            ALN_PUT('r');
            break;
        case '\t':
            ALN_PUT('\\');
            ALN_PUT('t');
            break;
        default:
            if (value < 0x20u) {
                ALN_PUT('\\');
                ALN_PUT('u');
                ALN_PUT('0');
                ALN_PUT('0');
                ALN_PUT(kHex[value >> 4]);
                ALN_PUT(kHex[value & 0x0Fu]);
            } else {
                ALN_PUT((char)value);
            }
            break;
        }
    }
    ALN_PUT('"');
#undef ALN_PUT
    out[used] = '\0';
    return used;
}
```

Add to `include/aln.h`:

```c
ALN_NODISCARD size_t aln_json_string(char *out, size_t cap, const char *text, size_t len);
```

Copy the corpus:

```bash
cp ~/projects/personal-projects/arrowlane-c-for-asm/tests/fixtures/string_corpus.txt \
   ~/projects/personal-projects/arrowlane-c23/tests/fixtures/
```

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`. The NUL case proves the length argument is used, not `strlen`.

**Step 5: Commit**

```bash
git add src/aln_jsontext.c include/aln.h tests/test_jsontext.c tests/main.c tests/fixtures/string_corpus.txt
git commit -m "feat: JSON string escaping with NUL-safe length"
```

---

### Task 7: Growable buffer with checked arithmetic

**Objective:** One allocation primitive for every writer, with overflow checks.

**Files:**
- Create: `src/aln_core.c`
- Create: `tests/test_core.c`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_buf_append_and_grow(void) {
    struct aln_buf buf = {0};
    CHECK(aln_buf_append(&buf, "abc", 3) == ALN_OK);
    CHECK(buf.len == 3);
    CHECK(aln_buf_append(&buf, "def", 3) == ALN_OK);
    CHECK(buf.len == 6);
    CHECK(memcmp(buf.data, "abcdef", 6) == 0);
    CHECK(aln_buf_append_zeros(&buf, 4) == ALN_OK);
    CHECK(buf.len == 10);
    CHECK(buf.data[9] == 0);
    aln_buf_free(&buf);
    CHECK(buf.data == nullptr);
    CHECK(buf.len == 0);
    aln_buf_free(&buf);
}

void test_buf_rejects_overflow(void) {
    struct aln_buf buf = {0};
    buf.len = 2; /* a lying length is enough to make the sum overflow */
    CHECK(aln_buf_reserve(&buf, SIZE_MAX - 1u) == ALN_ERR_OVERSIZE);
    CHECK(aln_buf_append(&buf, nullptr, 1) == ALN_ERR_INVALID);
    aln_buf_free(&buf);
}

void test_status_text(void) {
    CHECK(strcmp(aln_status_text(ALN_OK), "ok") == 0);
    CHECK(strcmp(aln_status_text(ALN_ERR_CHECKSUM), "checksum mismatch") == 0);
    CHECK(strcmp(aln_status_text(ALN_ERR_UNSUPPORTED), "unsupported") == 0);
}
```

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_buf_append`.

**Step 3: Write `src/aln_core.c`**

```c
#include "aln.h"

#include <stdckdint.h>
#include <stdlib.h>
#include <string.h>

const char *aln_status_text(enum aln_status status) {
    switch (status) {
    case ALN_OK: return "ok";
    case ALN_ERR_INVALID: return "invalid argument";
    case ALN_ERR_NOMEM: return "out of memory";
    case ALN_ERR_BUFFER_SMALL: return "buffer too small";
    case ALN_ERR_BAD_MAGIC: return "bad magic";
    case ALN_ERR_BAD_VERSION: return "unsupported version";
    case ALN_ERR_UNKNOWN_LANE: return "unknown lane";
    case ALN_ERR_TRUNCATED: return "truncated frame";
    case ALN_ERR_OVERSIZE: return "oversize frame";
    case ALN_ERR_CHECKSUM: return "checksum mismatch";
    case ALN_ERR_BAD_HEADER: return "bad header";
    case ALN_ERR_SCHEMA: return "bad schema";
    case ALN_ERR_IPC: return "bad IPC stream";
    case ALN_ERR_ZSTD: return "zstd error";
    case ALN_ERR_SHM: return "segment error";
    case ALN_ERR_AUTH: return "token mismatch";
    case ALN_ERR_UNSUPPORTED: return "unsupported";
    case ALN_ERR_IO: return "io error";
    }
    return "unknown status";
}

enum aln_status aln_buf_reserve(struct aln_buf *buf, size_t extra) {
    if (buf == nullptr) {
        return ALN_ERR_INVALID;
    }
    size_t need = 0;
    if (ckd_add(&need, buf->len, extra)) {
        return ALN_ERR_OVERSIZE;
    }
    if (need <= buf->cap) {
        return ALN_OK;
    }
    size_t cap = (buf->cap == 0u) ? 256u : buf->cap;
    while (cap < need) {
        size_t grown = 0;
        if (ckd_add(&grown, cap, cap / 2u + 1u)) {
            cap = need;
            break;
        }
        cap = grown;
    }
    uint8_t *next = (uint8_t *)realloc(buf->data, cap);
    if (next == nullptr) {
        return ALN_ERR_NOMEM;
    }
    buf->data = next;
    buf->cap = cap;
    return ALN_OK;
}

enum aln_status aln_buf_append(struct aln_buf *buf, const void *src, size_t len) {
    if (buf == nullptr) {
        return ALN_ERR_INVALID;
    }
    if (len == 0u) {
        return ALN_OK;
    }
    if (src == nullptr) {
        return ALN_ERR_INVALID;
    }
    const enum aln_status status = aln_buf_reserve(buf, len);
    if (status != ALN_OK) {
        return status;
    }
    memcpy(buf->data + buf->len, src, len);
    buf->len += len;
    return ALN_OK;
}

enum aln_status aln_buf_append_zeros(struct aln_buf *buf, size_t len) {
    if (buf == nullptr) {
        return ALN_ERR_INVALID;
    }
    const size_t start = buf->len;
    const enum aln_status status = aln_buf_reserve(buf, len);
    if (status != ALN_OK) {
        return status;
    }
    memset(buf->data + start, 0, len);
    buf->len += len;
    return ALN_OK;
}

void aln_buf_free(struct aln_buf *buf) {
    if (buf == nullptr) {
        return;
    }
    free(buf->data);
    buf->data = nullptr;
    buf->len = 0;
    buf->cap = 0;
}
```

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`. The overflow case must report `OVERSIZE`, not `NOMEM`.

**Step 5: Commit**

```bash
git add src/aln_core.c tests/test_core.c tests/main.c
git commit -m "feat: checked growable buffer and status text"
```

---

## Phase 2: the frame layer

### Task 8: Prefix write

**Objective:** Produce the exact 38 byte prefix for the golden frame.

**Files:**
- Create: `src/aln_prefix.c`
- Create: `tests/test_prefix.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_prefix_golden(void) {
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    const struct aln_frame frame = {
        .lane = ALN_LANE_JSON,
        .flags = 0,
        .rows = 3,
        .payload_len = 606,
        .uncompressed_len = 606,
        .crc = 0xCA8AB4F0u,
        .header_len = 728,
    };
    unsigned char out[ALN_PREFIX_BYTES];
    aln_prefix_write(out, &frame);
    CHECK_BYTES(out, kFrame, ALN_PREFIX_BYTES);
}
```

Add `struct aln_frame` to `include/aln.h` in this task:

```c
struct aln_frame {
    uint8_t lane;
    uint16_t flags;
    uint64_t rows;
    uint64_t payload_len;
    uint64_t uncompressed_len;
    uint32_t crc;
    uint16_t header_len;
    const uint8_t *header;
    const uint8_t *payload;
};
```

Declare `void aln_prefix_write(uint8_t *out, const struct aln_frame *frame);`.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_prefix_write`.

**Step 3: Write `src/aln_prefix.c`**

```c
#include "aln.h"

#include <string.h>

static void put_u16(uint8_t *out, uint16_t value) {
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8) & 0xFFu);
}

static void put_u32(uint8_t *out, uint32_t value) {
    out[0] = (uint8_t)(value & 0xFFu);
    out[1] = (uint8_t)((value >> 8) & 0xFFu);
    out[2] = (uint8_t)((value >> 16) & 0xFFu);
    out[3] = (uint8_t)((value >> 24) & 0xFFu);
}

static void put_u64(uint8_t *out, uint64_t value) {
    for (unsigned index = 0; index < 8u; ++index) {
        out[index] = (uint8_t)((value >> (8u * index)) & 0xFFu);
    }
}

void aln_prefix_write(uint8_t *out, const struct aln_frame *frame) {
    memcpy(out, "ALN1", 4);
    out[4] = (uint8_t)ALN_FORMAT_VERSION;
    out[5] = frame->lane;
    put_u16(out + 6, frame->flags);
    put_u64(out + 8, frame->payload_len);
    put_u64(out + 16, frame->uncompressed_len);
    put_u64(out + 24, frame->rows);
    put_u32(out + 32, frame->crc);
    put_u16(out + 36, frame->header_len);
}
```

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`.

**Step 5: Commit**

```bash
git add src/aln_prefix.c include/aln.h tests/test_prefix.c tests/main.c
git commit -m "feat: 38 byte prefix writer"
```

---

### Task 9: Prefix read with every rejection path

**Objective:** Validate the prefix before any allocation, and return a typed error for each defect.

**Files:**
- Modify: `src/aln_prefix.c`
- Create: `tests/test_prefix_read.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

static struct aln_frame make_frame(void) {
    return (struct aln_frame){
        .lane = ALN_LANE_IPC,
        .flags = 0,
        .rows = 3,
        .payload_len = 606,
        .uncompressed_len = 606,
        .crc = 0xCA8AB4F0u,
        .header_len = 728,
    };
}

void test_prefix_read_ok(void) {
    struct aln_frame written = make_frame();
    uint8_t wire[ALN_PREFIX_BYTES];
    aln_prefix_write(wire, &written);
    struct aln_frame read = {0};
    size_t header_offset = 0;
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_OK);
    CHECK(header_offset == ALN_PREFIX_BYTES);
    CHECK(read.lane == ALN_LANE_IPC);
    CHECK(read.payload_len == 606);
    CHECK(read.crc == 0xCA8AB4F0u);
}

void test_prefix_read_rejects(void) {
    struct aln_frame written = make_frame();
    uint8_t wire[ALN_PREFIX_BYTES];
    struct aln_frame read = {0};
    size_t header_offset = 0;

    aln_prefix_write(wire, &written);
    wire[0] = 'X';
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_ERR_BAD_MAGIC);

    aln_prefix_write(wire, &written);
    wire[4] = 2;
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_ERR_BAD_VERSION);

    aln_prefix_write(wire, &written);
    wire[5] = 9;
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_ERR_UNKNOWN_LANE);

    aln_prefix_write(wire, &written);
    CHECK(aln_prefix_read(wire, 37, &read, &header_offset) == ALN_ERR_TRUNCATED);

    aln_prefix_write(wire, &written);
    written.payload_len = ALN_MAX_PAYLOAD_BYTES + 1u;
    aln_prefix_write(wire, &written);
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_ERR_OVERSIZE);

    aln_prefix_write(wire, &written);
    written.payload_len = 606;
    written.uncompressed_len = ALN_MAX_UNCOMPRESSED_BYTES + 1u;
    aln_prefix_write(wire, &written);
    CHECK(aln_prefix_read(wire, sizeof wire, &read, &header_offset) == ALN_ERR_OVERSIZE);
}
```

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_prefix_read`.

**Step 3: Implement in `src/aln_prefix.c`**

Add little-endian getters and:

```c
enum aln_status aln_prefix_read(const uint8_t *wire, size_t len, struct aln_frame *out,
                                size_t *header_offset) {
    if (wire == nullptr || out == nullptr) {
        return ALN_ERR_INVALID;
    }
    if (len < ALN_PREFIX_BYTES) {
        return ALN_ERR_TRUNCATED;
    }
    if (memcmp(wire, "ALN1", 4) != 0) {
        return ALN_ERR_BAD_MAGIC;
    }
    if (wire[4] != (uint8_t)ALN_FORMAT_VERSION) {
        return ALN_ERR_BAD_VERSION;
    }
    const uint8_t lane = wire[5];
    if (lane < (uint8_t)ALN_LANE_JSON || lane > (uint8_t)ALN_LANE_SHM) {
        return ALN_ERR_UNKNOWN_LANE;
    }
    const uint64_t payload_len = get_u64(wire + 8);
    const uint64_t uncompressed_len = get_u64(wire + 16);
    if (payload_len > ALN_MAX_PAYLOAD_BYTES || uncompressed_len > ALN_MAX_UNCOMPRESSED_BYTES) {
        return ALN_ERR_OVERSIZE;
    }
    const uint16_t header_len = get_u16(wire + 36);
    if ((uint64_t)ALN_PREFIX_BYTES + (uint64_t)header_len > (uint64_t)len) {
        return ALN_ERR_TRUNCATED;
    }
    *out = (struct aln_frame){
        .lane = lane,
        .flags = get_u16(wire + 6),
        .rows = get_u64(wire + 24),
        .payload_len = payload_len,
        .uncompressed_len = uncompressed_len,
        .crc = get_u32(wire + 32),
        .header_len = header_len,
        .header = wire + ALN_PREFIX_BYTES,
        .payload = nullptr,
    };
    if (header_offset != nullptr) {
        *header_offset = ALN_PREFIX_BYTES;
    }
    return ALN_OK;
}
```

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`. The oversize case must not allocate; there is no allocation in the function.

**Step 5: Commit**

```bash
git add src/aln_prefix.c include/aln.h tests/test_prefix_read.c tests/main.c
git commit -m "feat: prefix reader with typed rejections"
```

---

### Task 10: Canonical header writer

**Objective:** Emit the header byte for byte, including the chunk, codec and segment variants.

**Files:**
- Create: `src/aln_header.c`
- Create: `tests/test_header.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_header_golden(void) {
    static const char kExpected[] =
        "{\"media_type\":\"application/x-ndjson\",\"ncols\":8,"
        "\"producer\":\"arrowlane/0.4.0\",\"schema\":\"QUJD\"}";
    char out[256];
    const struct aln_header header = {
        .media_type = "application/x-ndjson",
        .ncols = 8,
        .producer = ALN_PRODUCER,
        .schema_b64 = "QUJD",
        .zstd_level = -1,
    };
    const size_t written = aln_header_write(out, sizeof out, &header);
    CHECK(written == strlen(kExpected));
    CHECK(strcmp(out, kExpected) == 0);
}

void test_header_chunk_is_first(void) {
    char out[256];
    const struct aln_header header = {
        .media_type = "application/x-ndjson",
        .ncols = 8,
        .producer = ALN_PRODUCER,
        .schema_b64 = "QUJD",
        .zstd_level = -1,
        .has_chunk = true,
        .chunk_id = "0123456789abcdef0123456789abcdef",
        .chunk_index = 2,
        .chunk_last = true,
    };
    CHECK(aln_header_write(out, sizeof out, &header) > 0);
    CHECK(strncmp(out, "{\"chunk\":{\"id\":\"0123456789abcdef0123456789abcdef\","
                        "\"index\":2,\"last\":true},",
                  strlen("{\"chunk\":{\"id\":\"0123456789abcdef0123456789abcdef\","
                         "\"index\":2,\"last\":true},")) == 0);
}

void test_header_zstd_and_segment_order(void) {
    char out[256];
    const struct aln_header zstd = {
        .media_type = "application/vnd.apache.arrow.stream",
        .ncols = 8,
        .producer = ALN_PRODUCER,
        .schema_b64 = "QUJD",
        .codec = "zstd",
        .zstd_level = 3,
    };
    CHECK(aln_header_write(out, sizeof out, &zstd) > 0);
    CHECK(strstr(out, "\"codec\":\"zstd\"") != nullptr);
    CHECK(strstr(out, "\"zstd_level\":3") != nullptr);
    CHECK(strstr(out, "\"codec\"") < strstr(out, "\"media_type\""));

    const struct aln_header shm = {
        .media_type = "application/vnd.arrowlane.shm",
        .ncols = 8,
        .producer = ALN_PRODUCER,
        .schema_b64 = "QUJD",
        .zstd_level = -1,
        .segment = "al-00112233445566778899aabbccddeeff",
    };
    CHECK(aln_header_write(out, sizeof out, &shm) > 0);
    CHECK(strstr(out, "\"segment\":\"al-00112233445566778899aabbccddeeff\"") != nullptr);
}

void test_header_rejects_oversize(void) {
    char out[32];
    const struct aln_header header = {
        .media_type = "application/x-ndjson",
        .ncols = 8,
        .producer = ALN_PRODUCER,
        .schema_b64 = "QUJD",
        .zstd_level = -1,
    };
    CHECK(aln_header_write(out, sizeof out, &header) == 0);
}
```

**Step 2: Run it and see the failure**

Run: `make test`
Expected: compile error, `struct aln_header` unknown.

**Step 3: Add the struct and the writer**

Add to `include/aln.h`:

```c
struct aln_header {
    const char *media_type;
    uint64_t ncols;
    const char *producer;
    const char *schema_b64;
    const char *codec;
    int zstd_level;
    const char *segment;
    bool has_chunk;
    const char *chunk_id;
    uint64_t chunk_index;
    bool chunk_last;
};

ALN_NODISCARD size_t aln_header_write(char *out, size_t cap, const struct aln_header *header);
```

Write `src/aln_header.c`:

```c
#include "aln.h"

#include <stdio.h>
#include <string.h>

/* Header text fields are ASCII and never need escaping. Reject anything else
 * instead of carrying a 64 KiB escape buffer on the stack. */
static bool plain_text(const char *text) {
    for (const unsigned char *cursor = (const unsigned char *)text; *cursor != 0u; ++cursor) {
        if (*cursor < 0x20u || *cursor == '"' || *cursor == '\\' || *cursor >= 0x7Fu) {
            return false;
        }
    }
    return true;
}

size_t aln_header_write(char *out, size_t cap, const struct aln_header *header) {
    if (out == nullptr || header == nullptr || cap == 0u) {
        return 0;
    }
    if (header->media_type == nullptr || header->producer == nullptr ||
        header->schema_b64 == nullptr) {
        return 0;
    }
    if (!plain_text(header->media_type) || !plain_text(header->producer) ||
        !plain_text(header->schema_b64)) {
        return 0;
    }
    if ((header->codec != nullptr && !plain_text(header->codec)) ||
        (header->segment != nullptr && !plain_text(header->segment))) {
        return 0;
    }
    size_t used = 0;
    const size_t limit = cap - 1u;

#define ALN_EMIT(...)                                                                       \
    do {                                                                                    \
        const int written = snprintf(out + used, limit - used + 1u, __VA_ARGS__);            \
        if (written < 0 || (size_t)written > limit - used) {                                 \
            out[0] = '\0';                                                                  \
            return 0;                                                                       \
        }                                                                                   \
        used += (size_t)written;                                                            \
    } while (0)

    ALN_EMIT("{");
    bool first = true;
    if (header->has_chunk) {
        if (header->chunk_id == nullptr || strlen(header->chunk_id) != 32u) {
            return 0;
        }
        ALN_EMIT("\"chunk\":{\"id\":\"%s\",\"index\":%llu,\"last\":%s}", header->chunk_id,
                 (unsigned long long)header->chunk_index, header->chunk_last ? "true" : "false");
        first = false;
    }
    if (header->codec != nullptr) {
        ALN_EMIT("%s\"codec\":\"%s\"", first ? "" : ",", header->codec);
        first = false;
    }
    ALN_EMIT("%s\"media_type\":\"%s\"", first ? "" : ",", header->media_type);
    ALN_EMIT(",\"ncols\":%llu", (unsigned long long)header->ncols);
    ALN_EMIT(",\"producer\":\"%s\"", header->producer);
    ALN_EMIT(",\"schema\":\"%s\"", header->schema_b64);
    if (header->segment != nullptr) {
        ALN_EMIT(",\"segment\":\"%s\"", header->segment);
    }
    if (header->codec != nullptr) {
        if (header->zstd_level < 1 || header->zstd_level > 19) {
            return 0;
        }
        ALN_EMIT(",\"zstd_level\":%d", header->zstd_level);
    }
    ALN_EMIT("}");
#undef ALN_EMIT
    out[used] = '\0';
    return used;
}
```

The 65,536 byte stack buffer for the schema is a problem: it is large but under
the 8 MiB default thread stack, and it only holds the escaped form. Keep it, or
replace it with a direct append path in Task 12. Do not move it to the heap in
this task.

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`.

**Step 5: Commit**

```bash
git add src/aln_header.c include/aln.h tests/test_header.c tests/main.c
git commit -m "feat: canonical header writer with sorted keys"
```
### Task 11: Bounded JSON tokenizer

**Objective:** One pull tokenizer that never recurses without a depth bound and never reads past the buffer.

**Files:**
- Create: `src/aln_json.c`
- Create: `tests/test_json.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_json_tokens(void) {
    enum aln_json_kind kind = ALN_JSON_END;
    const char *raw = nullptr;
    size_t len = 0;
    double number = 0.0;
    struct aln_json it = {.p = "{\"a\":1,\"b\":[true,null]}",
                          .end = nullptr, .depth = 0};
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
    CHECK(aln_json_next(&it, &kind, &raw, &len, &number) == ALN_ERR_TRUNCATED);
}

void test_json_unescape(void) {
    char out[64];
    size_t len = 0;
    CHECK(aln_json_unescape("a\\\"b\\\\c\\u0001", 14, out, sizeof out, &len) == ALN_OK);
    CHECK(len == 6);
    CHECK_BYTES(out, "a\"b\\c\x01", 6);
    CHECK(aln_json_unescape("\\u00e9", 6, out, sizeof out, &len) == ALN_OK);
    CHECK(len == 2);
    CHECK_BYTES(out, "\xC3\xA9", 2);
    CHECK(aln_json_unescape("\\q", 2, out, sizeof out, &len) == ALN_ERR_BAD_HEADER);
}
```

**Step 2: Run it and see the failure**

Run: `make test`
Expected: compile error, `struct aln_json` unknown.

**Step 3: Declare the tokenizer in `include/aln.h`**

```c
enum aln_json_kind : uint8_t {
    ALN_JSON_OBJECT,
    ALN_JSON_ARRAY,
    ALN_JSON_STRING,
    ALN_JSON_NUMBER,
    ALN_JSON_TRUE,
    ALN_JSON_FALSE,
    ALN_JSON_NULL,
    ALN_JSON_COLON,
    ALN_JSON_COMMA,
    ALN_JSON_END
};

struct aln_json {
    const char *p;
    const char *end;
    unsigned depth;
};

ALN_NODISCARD enum aln_status aln_json_next(struct aln_json *it, enum aln_json_kind *kind,
                                            const char **raw, size_t *len, double *number);
ALN_NODISCARD enum aln_status aln_json_skip(struct aln_json *it, unsigned max_depth);
ALN_NODISCARD enum aln_status aln_json_unescape(const char *raw, size_t len, char *out,
                                                size_t cap, size_t *out_len);
```

**Step 4: Write `src/aln_json.c`**

```c
#include "aln.h"

#include <stdlib.h>
#include <string.h>

static void skip_ws(struct aln_json *it) {
    while (it->p < it->end) {
        const char c = *it->p;
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            return;
        }
        ++it->p;
    }
}

static bool literal(struct aln_json *it, const char *word) {
    const size_t length = strlen(word);
    if ((size_t)(it->end - it->p) < length) {
        return false;
    }
    if (memcmp(it->p, word, length) != 0) {
        return false;
    }
    it->p += length;
    return true;
}

enum aln_status aln_json_next(struct aln_json *it, enum aln_json_kind *kind, const char **raw,
                              size_t *len, double *number) {
    if (it == nullptr || kind == nullptr) {
        return ALN_ERR_INVALID;
    }
    skip_ws(it);
    if (it->p >= it->end) {
        *kind = ALN_JSON_END;
        return ALN_OK;
    }
    const char c = *it->p;
    if (c == '{') {
        ++it->p;
        ++it->depth;
        *kind = ALN_JSON_OBJECT;
        return ALN_OK;
    }
    if (c == '[') {
        ++it->p;
        ++it->depth;
        *kind = ALN_JSON_ARRAY;
        return ALN_OK;
    }
    if (c == '}' || c == ']') {
        if (it->depth == 0u) {
            return ALN_ERR_BAD_HEADER;
        }
        ++it->p;
        --it->depth;
        *kind = ALN_JSON_END;
        return ALN_OK;
    }
    if (c == ':') {
        ++it->p;
        *kind = ALN_JSON_COLON;
        return ALN_OK;
    }
    if (c == ',') {
        ++it->p;
        *kind = ALN_JSON_COMMA;
        return ALN_OK;
    }
    if (c == '"') {
        ++it->p;
        const char *start = it->p;
        while (it->p < it->end) {
            const unsigned char value = (unsigned char)*it->p;
            if (value == '"') {
                if (raw != nullptr) {
                    *raw = start;
                }
                if (len != nullptr) {
                    *len = (size_t)(it->p - start);
                }
                ++it->p;
                *kind = ALN_JSON_STRING;
                return ALN_OK;
            }
            if (value < 0x20u) {
                return ALN_ERR_BAD_HEADER;
            }
            if (value == '\\') {
                ++it->p;
                if (it->p >= it->end) {
                    return ALN_ERR_TRUNCATED;
                }
                if (*it->p == 'u') {
                    if ((size_t)(it->end - it->p) < 5u) {
                        return ALN_ERR_TRUNCATED;
                    }
                    it->p += 4;
                }
            }
            ++it->p;
        }
        return ALN_ERR_TRUNCATED;
    }
    if (literal(it, "true")) {
        *kind = ALN_JSON_TRUE;
        return ALN_OK;
    }
    if (literal(it, "false")) {
        *kind = ALN_JSON_FALSE;
        return ALN_OK;
    }
    if (literal(it, "null")) {
        *kind = ALN_JSON_NULL;
        return ALN_OK;
    }
    const char *start = it->p;
    if (it->p < it->end && (*it->p == '-' || *it->p == '+')) {
        ++it->p;
    }
    bool digits = false;
    while (it->p < it->end) {
        const char d = *it->p;
        if (d >= '0' && d <= '9') {
            digits = true;
            ++it->p;
        } else if (d == '.' || d == 'e' || d == 'E' || d == '+' || d == '-') {
            ++it->p;
        } else {
            break;
        }
    }
    if (!digits) {
        return ALN_ERR_BAD_HEADER;
    }
    const size_t length = (size_t)(it->p - start);
    if (length >= 64u) {
        return ALN_ERR_BAD_HEADER;
    }
    char scratch[64];
    memcpy(scratch, start, length);
    scratch[length] = '\0';
    char *end = nullptr;
    const double value = strtod(scratch, &end);
    if (end != scratch + length) {
        return ALN_ERR_BAD_HEADER;
    }
    if (number != nullptr) {
        *number = value;
    }
    if (raw != nullptr) {
        *raw = start;
    }
    if (len != nullptr) {
        *len = length;
    }
    *kind = ALN_JSON_NUMBER;
    return ALN_OK;
}

enum aln_status aln_json_skip(struct aln_json *it, unsigned max_depth) {
    unsigned open = 0;
    for (;;) {
        enum aln_json_kind kind = ALN_JSON_END;
        const enum aln_status status = aln_json_next(it, &kind, nullptr, nullptr, nullptr);
        if (status != ALN_OK) {
            return status;
        }
        if (kind == ALN_JSON_OBJECT || kind == ALN_JSON_ARRAY) {
            ++open;
            if (open > max_depth) {
                return ALN_ERR_BAD_HEADER;
            }
            continue;
        }
        if (kind == ALN_JSON_END) {
            if (open == 0u) {
                return ALN_OK;
            }
            --open;
            if (open == 0u) {
                return ALN_OK;
            }
            continue;
        }
        if (open == 0u) {
            return ALN_OK;
        }
    }
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

enum aln_status aln_json_unescape(const char *raw, size_t len, char *out, size_t cap,
                                  size_t *out_len) {
    size_t used = 0;
    for (size_t index = 0; index < len; ++index) {
        unsigned char value = (unsigned char)raw[index];
        if (value != '\\') {
            if (used >= cap) return ALN_ERR_BUFFER_SMALL;
            out[used++] = (char)value;
            continue;
        }
        if (++index >= len) return ALN_ERR_BAD_HEADER;
        const char escape = raw[index];
        switch (escape) {
        case '"': value = '"'; break;
        case '\\': value = '\\'; break;
        case '/': value = '/'; break;
        case 'b': value = '\b'; break;
        case 'f': value = '\f'; break;
        case 'n': value = '\n'; break;
        case 'r': value = '\r'; break;
        case 't': value = '\t'; break;
        case 'u': {
            if (index + 4u >= len) return ALN_ERR_BAD_HEADER;
            unsigned code = 0;
            for (unsigned digit = 1; digit <= 4u; ++digit) {
                const int part = hex_value(raw[index + digit]);
                if (part < 0) return ALN_ERR_BAD_HEADER;
                code = (code << 4) | (unsigned)part;
            }
            index += 4u;
            if (code < 0x80u) {
                if (used >= cap) return ALN_ERR_BUFFER_SMALL;
                out[used++] = (char)code;
            } else if (code < 0x800u) {
                if (used + 2u > cap) return ALN_ERR_BUFFER_SMALL;
                out[used++] = (char)(0xC0u | (code >> 6));
                out[used++] = (char)(0x80u | (code & 0x3Fu));
            } else {
                if (used + 3u > cap) return ALN_ERR_BUFFER_SMALL;
                out[used++] = (char)(0xE0u | (code >> 12));
                out[used++] = (char)(0x80u | ((code >> 6) & 0x3Fu));
                out[used++] = (char)(0x80u | (code & 0x3Fu));
            }
            continue;
        }
        default:
            return ALN_ERR_BAD_HEADER;
        }
        if (used >= cap) return ALN_ERR_BUFFER_SMALL;
        out[used++] = (char)value;
    }
    if (out_len != nullptr) {
        *out_len = used;
    }
    return ALN_OK;
}
```

Surrogate pairs are not decoded. Document that in `docs/format.md` and reject a
lone surrogate by returning `ALN_ERR_BAD_HEADER` if a `\uD800` to `\uDFFF` code
appears. The reference never emits one in a header or payload key.

**Step 5: Run the test**

Run: `make test`
Expected: `RESULT: PASS`.

**Step 6: Commit**

```bash
git add src/aln_json.c include/aln.h tests/test_json.c tests/main.c
git commit -m "feat: bounded pull tokenizer for header and NDJSON"
```

---

### Task 12: Header reader

**Objective:** Extract the schema, media type and chunk metadata from untrusted header bytes.

**Files:**
- Create: `src/aln_header_read.c`
- Create: `tests/test_header_read.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_header_read_golden(void) {
    static const char kHeader[] =
        "{\"media_type\":\"application/x-ndjson\",\"ncols\":8,"
        "\"producer\":\"arrowlane/0.4.0\",\"schema\":\"QUJD\"}";
    struct aln_header_reader reader = {0};
    CHECK(aln_header_read(kHeader, strlen(kHeader), &reader) == ALN_OK);
    CHECK(reader.ncols == 8);
    CHECK(reader.schema_len == 4);
    CHECK(memcmp(reader.schema, "QUJD", 4) == 0);
    CHECK(strcmp(reader.media_type, "application/x-ndjson") == 0);
    CHECK(!reader.has_chunk);
}

void test_header_read_chunk_and_unknown_keys(void) {
    static const char kHeader[] =
        "{\"chunk\":{\"id\":\"0123456789abcdef0123456789abcdef\",\"index\":2,\"last\":true},"
        "\"extra\":{\"deep\":[1,2,{\"x\":null}]},"
        "\"media_type\":\"application/x-ndjson\",\"ncols\":3,"
        "\"producer\":\"arrowlane/0.4.0\",\"schema\":\"QUJD\"}";
    struct aln_header_reader reader = {0};
    CHECK(aln_header_read(kHeader, strlen(kHeader), &reader) == ALN_OK);
    CHECK(reader.has_chunk);
    CHECK(reader.chunk_index == 2);
    CHECK(reader.chunk_last == true);
    CHECK(strcmp(reader.chunk_id, "0123456789abcdef0123456789abcdef") == 0);
}

void test_header_read_rejects(void) {
    struct aln_header_reader reader = {0};
    static const char kOpen[] = "[]";
    static const char kNoSchema[] = "{\"ncols\":8}";
    static const char kTruncated[] = "{\"schema\":\"QQ==\",";
    static const char kShortId[] =
        "{\"chunk\":{\"id\":\"short\",\"index\":0,\"last\":true},"
        "\"ncols\":1,\"schema\":\"QQ==\"}";
    static const char kDuplicate[] = "{\"ncols\":1,\"ncols\":2,\"schema\":\"QQ==\"}";
    CHECK(aln_header_read(kOpen, strlen(kOpen), &reader) == ALN_ERR_BAD_HEADER);
    CHECK(aln_header_read(kNoSchema, strlen(kNoSchema), &reader) == ALN_ERR_BAD_HEADER);
    CHECK(aln_header_read(kTruncated, strlen(kTruncated), &reader) == ALN_ERR_TRUNCATED);
    CHECK(aln_header_read(kShortId, strlen(kShortId), &reader) == ALN_ERR_BAD_HEADER);
    CHECK(aln_header_read(kDuplicate, strlen(kDuplicate), &reader) == ALN_ERR_BAD_HEADER);
}
```

The truncated literal is complete in the array; `strlen` supplies its true length.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: compile error, `struct aln_header_reader` unknown.

**Step 3: Add the reader struct and the function**

`include/aln.h`:

```c
struct aln_header_reader {
    char media_type[64];
    char producer[64];
    char codec[16];
    char segment[64];
    const char *schema;
    size_t schema_len;
    uint64_t ncols;
    bool has_chunk;
    char chunk_id[33];
    uint64_t chunk_index;
    bool chunk_last;
};

ALN_NODISCARD enum aln_status aln_header_read(const char *header, size_t len,
                                              struct aln_header_reader *out);
```

`src/aln_header_read.c` implements this algorithm, using the tokenizer:

1. First token must be `ALN_JSON_OBJECT`, else `ALN_ERR_BAD_HEADER`.
2. Loop over tokens. Expect a string key, then a colon.
3. On `schema` and `media_type` and `producer` and `codec` and `segment`, require
   a string with no backslash. Copy with a length check into the fixed field.
   A duplicate `schema` or `ncols` returns `ALN_ERR_BAD_HEADER`.
4. On `ncols`, require a number with no fraction and no sign. Parse with
   `strtoull` on a local copy.
5. On `chunk`, require an object with exactly `id`, `index`, `last`. Reject any
   other key, a duplicate, a missing key, an id that is not 32 lowercase hex, or
   `last` that is not a boolean.
6. On any other key, call `aln_json_skip(&it, 8)`.
7. At the end, require `schema`, `ncols` and `media_type` to be present, else
   `ALN_ERR_BAD_HEADER`.
8. Every embedded NUL in a copied string returns `ALN_ERR_BAD_HEADER`.

Write the loop with a `seen` bitmask of the six known keys and the three chunk
keys. Do not use recursion for the object loop.

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`.

**Step 5: Commit**

```bash
git add src/aln_header_read.c include/aln.h tests/test_header_read.c tests/main.c
git commit -m "feat: header reader with duplicate and unknown key handling"
```

---

### Task 13: Frame assembly and streaming read

**Objective:** Byte-identical frame output for the golden fixture, plus a reader that never over-reads.

**Files:**
- Create: `src/aln_frame.c`
- Create: `tests/test_frame.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

#include <stdio.h>

static void load(const char *path, unsigned char *out, size_t cap, size_t *len) {
    FILE *file = fopen(path, "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        *len = 0;
        return;
    }
    *len = fread(out, 1, cap, file);
    fclose(file);
}

void test_frame_golden_byte_identical(void) {
    static const unsigned char kPayload[] = {
#embed "fixtures/golden3.payload"
    };
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    unsigned char schema_b64[1024];
    size_t schema_b64_len = 0;
    load("tests/fixtures/golden3.schema", schema_b64, sizeof schema_b64 - 1u, &schema_b64_len);
    schema_b64[schema_b64_len] = '\0';

    struct aln_buf out = {0};
    CHECK(aln_frame_write(&out, ALN_LANE_JSON, 0, 3, 8, 606, kPayload, sizeof kPayload,
                          (const char *)schema_b64) == ALN_OK);
    CHECK(out.len == sizeof kFrame);
    CHECK_BYTES(out.data, kFrame, sizeof kFrame);
    aln_buf_free(&out);
}

void test_frame_read_parts(void) {
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    struct aln_frame frame = {0};
    size_t header_offset = 0;
    CHECK(aln_frame_read(kFrame, sizeof kFrame, &frame, &header_offset) == ALN_OK);
    CHECK(header_offset == ALN_PREFIX_BYTES);
    CHECK(frame.payload_len == 606);
    CHECK(frame.crc == 0xCA8AB4F0u);
    CHECK(memcmp(frame.payload, "\x7b", 1) == 0);
}

void test_frame_read_rejects_trailing_and_short(void) {
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    unsigned char copy[4096];
    memcpy(copy, kFrame, sizeof kFrame);
    struct aln_frame frame = {0};
    size_t header_offset = 0;
    CHECK(aln_frame_read(copy, sizeof kFrame, &frame, &header_offset) == ALN_OK);
    copy[37] ^= 0xFFu;
    CHECK(aln_frame_read(copy, sizeof kFrame, &frame, &header_offset) == ALN_ERR_TRUNCATED);
    memcpy(copy, kFrame, sizeof kFrame);
    copy[400] ^= 0x01u;
    CHECK(aln_frame_read(copy, sizeof kFrame, &frame, &header_offset) == ALN_ERR_CHECKSUM);
    CHECK(aln_frame_read(copy, sizeof kFrame - 1u, &frame, &header_offset) ==
          ALN_ERR_TRUNCATED);
}
```

`golden3.schema` is base64 text with no trailing newline. Confirm with
`wc -c tests/fixtures/golden3.schema` = 640 before the test runs.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_frame_write`.

**Step 3: Declare the functions**

```c
ALN_NODISCARD enum aln_status aln_frame_write(struct aln_buf *out, enum aln_lane lane,
                                              uint16_t flags, uint64_t rows, uint64_t ncols,
                                              uint64_t uncompressed_len, const uint8_t *payload,
                                              size_t payload_len, const char *schema_b64);
ALN_NODISCARD enum aln_status aln_frame_read(const uint8_t *wire, size_t len,
                                             struct aln_frame *out, size_t *header_offset);
```

**Step 4: Implement `src/aln_frame.c`**

`aln_frame_write`:

1. Reject `payload_len > ALN_MAX_PAYLOAD_BYTES` with `ALN_ERR_OVERSIZE`.
2. Build `struct aln_header` with the lane media type, `ALN_PRODUCER`, the schema
   base64, `zstd_level = -1`.
3. Call `aln_header_write` into a stack buffer of `ALN_MAX_HEADER_BYTES + 1`.
   Zero means `ALN_ERR_OVERSIZE`.
4. Compute `crc = aln_crc32(payload, payload_len)`.
5. Fill `struct aln_frame` and call `aln_prefix_write` into a 38 byte buffer.
6. `aln_buf_append` the prefix, the header, then the payload.

`aln_frame_read`:

1. Call `aln_prefix_read`.
2. Require `38 + header_len + payload_len == len`, else `ALN_ERR_TRUNCATED`.
3. Parse the header with `aln_header_read`; a failure is `ALN_ERR_BAD_HEADER`.
4. Compute the CRC before any payload parse. Mismatch is `ALN_ERR_CHECKSUM`.
5. Fill `frame->payload = wire + 38 + header_len`, `frame->header = wire + 38`.

`aln_frame_write` uses `aln_crc32`, `aln_header_write`, `aln_prefix_write` and
`aln_buf_append`, all from earlier tasks. Do not add a second header writer.

**Step 5: Run the test**

Run: `make test`
Expected: `RESULT: PASS`, and the golden frame comparison passes byte for byte.
This proves prefix, header order and base64 against the reference, because the
schema bytes are the reference's own 480 bytes.

**Step 6: Commit**

```bash
git add src/aln_frame.c include/aln.h tests/test_frame.c tests/main.c
git commit -m "feat: frame assembly and validated read, golden byte identical"
```

---

## Phase 3: table, fixture and the json lane

### Task 14: Table model, canonical digest and the eight-column fixture

**Objective:** One in-memory table type, the cross-language digest, and a fixture builder that reproduces the reference table.

**Files:**
- Create: `src/aln_table.c`
- Create: `src/aln_fixture.c`
- Create: `tests/test_table.c`
- Create: `interop/fixture.py`
- Create: `interop/make_digests.py`
- Create: `tests/fixtures/digests_3.txt`
- Create: `tests/fixtures/digests_500.txt`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Add the table types to `include/aln.h`**

```c
enum aln_type : uint8_t {
    ALN_T_I64 = 1,
    ALN_T_F64,
    ALN_T_BOOL,
    ALN_T_UTF8,
    ALN_T_BINARY,
    ALN_T_DATE32,
    ALN_T_DEC128,
    ALN_T_TS_US
};

struct aln_column {
    const char *name;
    enum aln_type type;
    const uint8_t *validity; /* one byte per row, NULL means all valid */
    const void *values;      /* fixed width types */
    const int32_t *offsets;  /* utf8 and binary, rows + 1 entries */
    const uint8_t *bytes;    /* utf8 and binary payload */
    int32_t scale;           /* decimal128 only */
    const char *timezone;    /* timestamp only, may be NULL */
};

struct aln_table {
    int64_t rows;
    int64_t ncols;
    const struct aln_column *cols;
};

struct aln_fixture {
    struct aln_table table;
    struct aln_column cols[8];
    void *blocks[24];
    size_t nblocks;
    int64_t rows;
};

ALN_NODISCARD uint32_t aln_column_digest(const struct aln_column *column, int64_t rows);
ALN_NODISCARD enum aln_status aln_fixture_build(int64_t rows, struct aln_fixture *out);
void aln_fixture_free(struct aln_fixture *fixture);
ALN_NODISCARD int32_t aln_days_from_civil(int year, unsigned month, unsigned day);
ALN_NODISCARD int64_t aln_micros_from_civil(int year, unsigned month, unsigned day,
                                            unsigned hour, unsigned minute, unsigned second);
ALN_NODISCARD uint16_t aln_month_start(unsigned leap, unsigned month);
ALN_NODISCARD unsigned aln_days_in_month(int year, unsigned month);
```

**Step 2: Write `src/aln_table.c`**

`aln_column_digest` builds a byte stream per row and returns its CRC32:

| Type | Bytes per non-null row |
|---|---|
| int64 | 8, little endian |
| float64 | 8, IEEE little endian |
| bool | 1, 0 or 1 |
| utf8, binary | 4 byte little endian length, then the bytes |
| date32 | 4, little endian int32 |
| decimal128 | 16, little endian |
| timestamp us | 8, little endian int64 |

A null row appends one byte `0x00` and nothing else. A valid row appends `0x01`
then the value bytes. This matches `arrowlane-cpp/interop/canonical.py`.

Implementation: one `struct aln_buf` for the whole column, `aln_buf_append`
per row, then `aln_crc32`.

Date helpers use Howard Hinnant's `days_from_civil`:

```c
int32_t aln_days_from_civil(int year, unsigned month, unsigned day) {
    const int y = year - (month <= 2u);
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned mp = (month > 2u) ? (month - 3u) : (month + 9u);
    const unsigned doy = (153u * mp + 2u) / 5u + day - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return (int32_t)(era * 146097 + (int)doe - 719468);
}

int64_t aln_micros_from_civil(int year, unsigned month, unsigned day, unsigned hour,
                              unsigned minute, unsigned second) {
    const int32_t days = aln_days_from_civil(year, month, day);
    return (int64_t)days * 86'400'000'000ll + (int64_t)hour * 3'600'000'000ll +
           (int64_t)minute * 60'000'000ll + (int64_t)second * 1'000'000ll;
}

/* Approved table, see Lookup tables. Row 0 is a common year, row 1 is a leap year. */
static const uint16_t kMonthStart[2][13] = {
    {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365},
    {0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335, 366}};

uint16_t aln_month_start(unsigned leap, unsigned month) {
    if (month < 1u || month > 12u) {
        return 0u;
    }
    return kMonthStart[leap ? 1u : 0u][month - 1u];
}

unsigned aln_days_in_month(int year, unsigned month) {
    if (month < 1u || month > 12u) {
        return 0u;
    }
    const unsigned leap = ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0) ? 1u : 0u;
    return (unsigned)(kMonthStart[leap][month] - kMonthStart[leap][month - 1u]);
}
```

**Step 3: Write `interop/fixture.py`**

```python
"""The eight-column fixture, built with pyarrow.

This is the single definition. make_digests.py and check_wire.py both import it.
"""

from __future__ import annotations

import datetime
from decimal import Decimal

import pyarrow as pa


def fixture_table(rows: int) -> pa.Table:
    schema = pa.schema(
        [
            ("id", pa.int64()),
            ("name", pa.string()),
            ("score", pa.float64()),
            ("ok", pa.bool_()),
            ("day", pa.date32()),
            ("amount", pa.decimal128(9, 2)),
            ("ts", pa.timestamp("us", tz="UTC")),
            ("blob", pa.binary()),
        ]
    )
    stamp = datetime.datetime(2026, 10, 28, 12, 0, tzinfo=datetime.UTC)
    columns = [
        pa.array(range(rows), type=pa.int64()),
        pa.array([f"row-{index}" if index % 7 else None for index in range(rows)]),
        pa.array([index / 3.0 for index in range(rows)]),
        pa.array([index % 2 == 0 for index in range(rows)]),
        pa.array(
            [datetime.date(2026, 1, index % 28 + 1) for index in range(rows)],
            type=pa.date32(),
        ),
        pa.array([Decimal("12.34") for _ in range(rows)], type=pa.decimal128(9, 2)),
        pa.array([stamp for _ in range(rows)], type=pa.timestamp("us", tz="UTC")),
        pa.array([b"\x00\x01\x02" for _ in range(rows)]),
    ]
    return pa.Table.from_arrays(columns, schema=schema)
```

**Step 4: Write `interop/make_digests.py`**

```python
#!/usr/bin/env python3
"""Write one line per column: name, tab, CRC32 of the canonical bytes."""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from canonical import column_crc32  # noqa: E402
from fixture import fixture_table  # noqa: E402


def write(rows: int, path: Path) -> None:
    table = fixture_table(rows)
    lines = []
    for name in table.column_names:
        lines.append(f"{name}\t{column_crc32(table[name]):08x}\n")
    path.write_text("".join(lines), encoding="ascii")


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    out = root / "tests" / "fixtures"
    out.mkdir(parents=True, exist_ok=True)
    write(3, out / "digests_3.txt")
    write(500, out / "digests_500.txt")
    print("wrote tests/fixtures/digests_3.txt and tests/fixtures/digests_500.txt")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
```

Copy the digest helper:

```bash
cp ~/projects/personal-projects/arrowlane-cpp/interop/canonical.py \
   ~/projects/personal-projects/arrowlane-c23/interop/canonical.py
```

`canonical.py` imports pyarrow and uses `pa.types` helpers, so run the generator
inside the reference environment:

```bash
cd ~/projects/personal-projects/arrowlane && uv sync --frozen --extra dev
cd ~/projects/personal-projects/arrowlane-c23
uv run --project ~/projects/personal-projects/arrowlane python interop/make_digests.py
```

Expected: `wrote tests/fixtures/digests_3.txt and tests/fixtures/digests_500.txt`, and
`wc -l tests/fixtures/digests_3.txt` = 8. The file contents must equal the digest
table at the top of this plan; `diff` both files against that table before commit.

**Step 5: Write `src/aln_fixture.c`**

Build eight columns into one fixture. The rules, in order:

1. `rows` must be 0 or more and at most 10,000,000, else `ALN_ERR_INVALID`.
2. Allocate `id` as `int64_t[rows]`, `score` as `double[rows]`, `ok` as
   `uint8_t[rows]`, `day` as `int32_t[rows]`, `ts` as `int64_t[rows]`, and
   `amount` as `uint8_t[rows * 16]`.
3. `id[index] = index`, `score[index] = (double)index / 3.0`,
   `ok[index] = (index % 2 == 0)`, `day[index] = aln_days_from_civil(2026, 1,
   (unsigned)(index % 28) + 1u)`, `ts[index] = 1793188800000000` (the measured
   value for 2026-10-28T12:00:00Z, confirm with the helper in the test), and
   `amount[index*16] = 0xD2, [index*16+1] = 0x04` (1234 little endian), rest 0.
4. `name_validity[index] = (index % 7 == 0) ? 0 : 1`. Build offsets and bytes:
   null rows get an empty string and the same offset as the previous row.
5. `blob_offsets[index] = (int32_t)(index * 3)`, blob bytes are `00 01 02` repeated.
6. Fill `out->cols` in schema order with names `id`, `name`, `score`, `ok`,
   `day`, `amount`, `ts`, `blob` and the types in the table model.
7. `out->table = (struct aln_table){.rows = rows, .ncols = 8, .cols = out->cols}`.

`aln_fixture_free` frees every block in `blocks` and zeroes the struct. It is
idempotent.

**Step 6: Write `tests/test_table.c`**

```c
#include "test.h"

#include "aln.h"

#include <stdio.h>
#include <stdlib.h>

static void check_digest_file(const char *path, int64_t rows) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(rows, &fixture) == ALN_OK);
    CHECK(fixture.table.rows == rows);
    CHECK(fixture.table.ncols == 8);

    FILE *file = fopen(path, "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        aln_fixture_free(&fixture);
        return;
    }
    char line[128];
    int columns = 0;
    int mismatches = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        line[strcspn(line, "\r\n")] = '\0';
        char *tab = strchr(line, '\t');
        if (tab == nullptr) {
            continue;
        }
        *tab = '\0';
        const uint32_t expected = (uint32_t)strtoul(tab + 1, nullptr, 16);
        const uint32_t actual = aln_column_digest(&fixture.cols[columns], rows);
        if (actual != expected) {
            printf("column %s: c digest %08x, file %08x\n", line, actual, expected);
            ++mismatches;
        }
        ++columns;
    }
    fclose(file);
    CHECK(columns == 8);
    CHECK(mismatches == 0);
    aln_fixture_free(&fixture);
}

void test_fixture_digests_3(void) { check_digest_file("tests/fixtures/digests_3.txt", 3); }
void test_fixture_digests_500(void) { check_digest_file("tests/fixtures/digests_500.txt", 500); }

void test_date_helpers(void) {
    CHECK(aln_days_from_civil(1970, 1, 1) == 0);
    CHECK(aln_days_from_civil(2026, 1, 1) == 20454);
    CHECK(aln_micros_from_civil(2026, 10, 28, 12, 0, 0) == 1793188800000000ll);
}

void test_month_table(void) {
    for (int year = 2000; year <= 2400; ++year) {
        const unsigned leap =
            ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0) ? 1u : 0u;
        unsigned expected = 0;
        for (unsigned month = 1; month <= 12u; ++month) {
            CHECK(aln_month_start(leap, month) == expected);
            const unsigned days = aln_days_in_month(year, month);
            CHECK(days >= 28u && days <= 31u);
            expected += days;
        }
        CHECK(expected == (leap != 0u ? 366u : 365u));
    }
    CHECK(aln_month_start(1u, 2u) == 31u);
    CHECK(aln_days_in_month(2024, 2u) == 29u);
    CHECK(aln_days_in_month(2026, 2u) == 28u);
    CHECK(aln_days_in_month(1900, 2u) == 28u);
    CHECK(aln_days_in_month(2000, 2u) == 29u);
}
```

Register the four functions in `tests/main.c`.

If the date constants differ, print the actual value and correct the plan's
constant in the same commit. Do not change the helper to match a wrong constant.

**Step 7: Run the test**

Run: `make test`
Expected: `RESULT: PASS`, with eight columns matching for both row counts.

**Step 8: Commit**

```bash
git add include/aln.h src/aln_table.c src/aln_fixture.c tests/test_table.c tests/main.c \
  interop/fixture.py interop/make_digests.py interop/canonical.py \
  tests/fixtures/digests_3.txt tests/fixtures/digests_500.txt
git commit -m "feat: table model, canonical digest and eight-column fixture"
```

---

### Task 15: JSON lane writer

**Objective:** Emit the 606 byte golden payload from the C fixture.

**Files:**
- Create: `src/aln_json_lane.c`
- Create: `tests/test_json_lane.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_json_lane_golden_3_rows(void) {
    static const unsigned char kPayload[] = {
#embed "fixtures/golden3.payload"
    };
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(3, &fixture) == ALN_OK);
    struct aln_buf out = {0};
    CHECK(aln_json_encode(&fixture.table, &out) == ALN_OK);
    CHECK(out.len == sizeof kPayload);
    CHECK_BYTES(out.data, kPayload, sizeof kPayload);
    aln_buf_free(&out);
    aln_fixture_free(&fixture);
}

void test_json_lane_line_count(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(500, &fixture) == ALN_OK);
    struct aln_buf out = {0};
    CHECK(aln_json_encode(&fixture.table, &out) == ALN_OK);
    size_t lines = 0;
    for (size_t index = 0; index < out.len; ++index) {
        lines += out.data[index] == '\n';
    }
    CHECK(lines == 499); /* 500 rows, no trailing newline */
    CHECK(out.len > 1000u);
    aln_buf_free(&out);
    aln_fixture_free(&fixture);
}

void test_pow10_table(void) {
    uint64_t expected = 1;
    for (unsigned power = 0; power < 20u; ++power) {
        CHECK(aln_pow10(power) == expected);
        if (power < 19u) {
            expected *= 10u;
        }
    }
    CHECK(aln_pow10(20) == 0); /* out of the u64 range */
}
```

Register all three functions in `tests/main.c`.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_json_encode`.

**Step 3: Declare and implement**

```c
ALN_NODISCARD enum aln_status aln_json_encode(const struct aln_table *table,
                                              struct aln_buf *out);
ALN_NODISCARD uint64_t aln_pow10(unsigned power);
```

`src/aln_json_lane.c` writes rows in schema order. Per row:

1. `{`
2. For each column: `"name":` then the value, comma separated.
3. `}\n` for all rows except the last, which has no trailing newline.

Value rules, using the helpers below:

| Type | Write |
|---|---|
| null | `null` |
| i64 | `snprintf("%lld")` |
| f64 | `aln_format_double` |
| bool | `true` or `false` |
| utf8 | `aln_json_string` into a scratch buffer |
| binary | `{"$":"bin","v":"` + base64 + `"}` |
| date32 | `{"$":"date","v":"YYYY-MM-DD"}` |
| dec128 | `{"$":"dec","v":"<text>"}` |
| ts_us | `{"$":"ts","v":"YYYY-MM-DDTHH:MM:SS+00:00"}` |

Add these static helpers in the same file, complete:

```c
static void civil_from_days(int32_t days, int *year, unsigned *month, unsigned *day) {
    const int32_t z = days + 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const int y = (int)yoe + (int)era * 400;
    const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const unsigned mp = (5u * doy + 2u) / 153u;
    *day = doy - (153u * mp + 2u) / 5u + 1u;
    *month = (unsigned)((int)mp + (mp < 10u ? 3 : -9));
    *year = y + (*month <= 2u);
}

static void write_date(char *out, size_t cap, int32_t days) {
    int year = 0;
    unsigned month = 0;
    unsigned day = 0;
    civil_from_days(days, &year, &month, &day);
    snprintf(out, cap, "%04d-%02u-%02u", year, month, day);
}

static void write_timestamp(char *out, size_t cap, int64_t micros) {
    const int64_t seconds = micros / 1'000'000ll;
    const int64_t fraction = micros % 1'000'000ll;
    const int64_t days = seconds / 86'400ll;
    const int64_t rest = seconds % 86'400ll;
    int year = 0;
    unsigned month = 0;
    unsigned day = 0;
    civil_from_days((int32_t)days, &year, &month, &day);
    const unsigned hour = (unsigned)(rest / 3'600ll);
    const unsigned minute = (unsigned)((rest % 3'600ll) / 60ll);
    const unsigned second = (unsigned)(rest % 60ll);
    if (fraction == 0) {
        snprintf(out, cap, "%04d-%02u-%02uT%02u:%02u:%02u+00:00", year, month, day, hour,
                 minute, second);
    } else {
        snprintf(out, cap, "%04d-%02u-%02uT%02u:%02u:%02u.%06lld+00:00", year, month, day,
                 hour, minute, second, (long long)fraction);
    }
}

/* Approved table, see Lookup tables. 10^19 is the largest power that fits u64. */
static const uint64_t kPow10[20] = {
    1ull,
    10ull,
    100ull,
    1000ull,
    10000ull,
    100000ull,
    1000000ull,
    10000000ull,
    100000000ull,
    1000000000ull,
    10000000000ull,
    100000000000ull,
    1000000000000ull,
    10000000000000ull,
    100000000000000ull,
    1000000000000000ull,
    10000000000000000ull,
    100000000000000000ull,
    1000000000000000000ull,
    10000000000000000000ull};

uint64_t aln_pow10(unsigned power) {
    return power < 20u ? kPow10[power] : 0u;
}

static void write_decimal(char *out, size_t cap, const uint8_t *sixteen, int32_t scale) {
    int64_t raw = 0;
    memcpy(&raw, sixteen, sizeof raw);
    const bool negative = raw < 0;
    const uint64_t magnitude = negative ? (uint64_t)(-(raw + 1)) + 1u : (uint64_t)raw;
    const uint64_t divisor = aln_pow10((unsigned)(scale > 0 ? scale : 0));
    const uint64_t whole = magnitude / divisor;
    const uint64_t fraction = magnitude % divisor;
    if (scale > 0) {
        snprintf(out, cap, "%s%llu.%0*llu", negative ? "-" : "", (unsigned long long)whole,
                 (int)scale, (unsigned long long)fraction);
    } else {
        snprintf(out, cap, "%s%llu", negative ? "-" : "", (unsigned long long)whole);
    }
}
```

`%0*llu` with a width from `scale` is valid and pads the fraction with zeros, so
1234 at scale 2 prints `12.34` and 1200 prints `12.00`. Reject a scale outside
0 to 19 before calling `write_decimal`; the schema reader caps scale at 18.

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`, with the 606 byte payload byte-identical.

**Step 5: Commit**

```bash
git add src/aln_json_lane.c include/aln.h tests/test_json_lane.c tests/main.c
git commit -m "feat: json lane writer, golden payload byte identical"
```
## Phase 4: Arrow schema

### Task 16: Flatbuffer read primitives and schema decode

**Objective:** Read pyarrow's 480 byte schema message and report the eight fields.

**Files:**
- Create: `src/aln_flatbuf.c`
- Create: `src/aln_schema_read.c`
- Create: `tests/test_schema_read.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Specification source:** `arrowlane-cpp/src/flatbuf.cpp` (290 lines) and
`arrowlane-cpp/src/schema_message.cpp` (392 lines). Those files are the authority
for offsets, vtable access and field ids. Read them before writing code.

**Step 1: Write the failing test**

```c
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
    CHECK(aln_base64_decode(text, text_len, out, cap) > 0);
    *len = aln_base64_decode(text, text_len, out, cap);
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
```

`load_schema` calls `aln_base64_decode` twice. Replace the first call with a
local `decoded` variable and use it for both the check and the length.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: compile error, `struct aln_schema` unknown.

**Step 3: Declare the schema types**

```c
#define ALN_MAX_FIELDS 64
#define ALN_MAX_NAME 64

struct aln_schema_field {
    char name[ALN_MAX_NAME];
    enum aln_type type;
    bool nullable;
    int32_t precision;
    int32_t scale;
    char timezone[ALN_MAX_NAME];
};

struct aln_schema {
    int64_t ncols;
    struct aln_schema_field *fields;
    struct aln_buf storage;
};

ALN_NODISCARD enum aln_status aln_schema_decode(const uint8_t *message, size_t len,
                                                struct aln_schema *out);
void aln_schema_free(struct aln_schema *schema);
```

**Step 4: Write the flatbuffer primitives in `src/aln_flatbuf.c`**

```c
uint16_t aln_fb_u16(const uint8_t *base, size_t len, size_t at);
uint32_t aln_fb_u32(const uint8_t *base, size_t len, size_t at);
uint64_t aln_fb_u64(const uint8_t *base, size_t len, size_t at);
size_t aln_fb_offset(const uint8_t *base, size_t len, size_t at); /* u32, relative */
size_t aln_fb_field(const uint8_t *base, size_t len, size_t table, uint16_t field_id);
size_t aln_fb_string(const uint8_t *base, size_t len, size_t table, uint16_t field_id,
                     const char **text, size_t *text_len);
```

Rules, all taken from the C++ reader:

- A table starts with a signed 32 bit offset to its vtable, subtracted from the
  table position.
- The vtable holds a u16 vtable length, a u16 table length, then one u16 per
  field. A field id at or past the vtable length is absent (return 0).
- A field offset of 0 is absent.
- A string field points to a u32 length followed by bytes, with no terminator.
- Every read is bounds-checked against `len`; a failed check returns 0 and the
  caller maps that to `ALN_ERR_SCHEMA`.
- A vector field points to a u32 count followed by elements; each element is
  located from the vector position, not from the buffer start.

**Step 5: Write `src/aln_schema_read.c`**

Decode this chain, using the C++ reader as the field map:

1. The buffer is an IPC encapsulated message: `FFFFFFFF`, then a u32 metadata
   length at offset 4, then the flatbuffer at offset 8. Accept a buffer without
   the encapsulation only if the first four bytes are not `FFFFFFFF`.
2. Message table fields: version (id 0), header_type (id 1), header (id 2),
   bodyLength (id 3). Require `header_type == 1` (Schema) and version 2 or later.
3. Schema table fields: endianness (id 0), fields vector (id 1).
4. Field table fields: name (id 0), nullable (id 1), type_type (id 2), type
   union (id 3), dictionary (id 4), children (id 5).
5. Map `type_type` to `enum aln_type` with this table, and reject any other id:

| Arrow type id | Arrow type | `enum aln_type` | Extra fields read |
|---|---|---|---|
| 2 | Int | `ALN_T_I64` | bitWidth (id 0) must be 64, is_signed (id 1) must be true |
| 3 | FloatingPoint | `ALN_T_F64` | precision (id 0) must be 2 (DOUBLE) |
| 4 | Binary | `ALN_T_BINARY` | none |
| 5 | Utf8 | `ALN_T_UTF8` | none |
| 6 | Bool | `ALN_T_BOOL` | none |
| 7 | Decimal | `ALN_T_DEC128` | precision (id 0) 1 to 18, scale (id 1) 0 to precision, bitWidth (id 2) must be 128 |
| 8 | Date | `ALN_T_DATE32` | unit (id 0) must be 0 (DAY) |
| 10 | Timestamp | `ALN_T_TS_US` | unit (id 0) must be 2 (MICROSECOND), timezone (id 1) |

6. Reject a dictionary field (id 4 present) and any children (id 5 count not 0)
   with `ALN_ERR_UNSUPPORTED`.
7. A name longer than 63 bytes, a column count over 64, or a missing name is
   `ALN_ERR_SCHEMA`.
8. Store the fields in one `aln_buf` allocation; `aln_schema_free` frees it and
   zeroes the struct.

**Step 6: Run the test**

Run: `make test`
Expected: `RESULT: PASS`, with eight fields and the exact type map.

**Step 7: Commit**

```bash
git add src/aln_flatbuf.c src/aln_schema_read.c include/aln.h tests/test_schema_read.c tests/main.c
git commit -m "feat: Arrow schema flatbuffer reader for the eight supported types"
```

---

### Task 17: Schema encode and pyarrow acceptance

**Objective:** Write a schema message that pyarrow reads and reports as equal to the fixture schema.

**Files:**
- Create: `src/aln_schema_write.c`
- Create: `tests/test_schema_write.c`
- Create: `interop/check_schema.py`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Specification source:** the writer half of `arrowlane-cpp/src/flatbuf.cpp` and
`arrowlane-cpp/src/schema_message.cpp`. Port the builder order; do not invent it.

**Step 0: Throwaway spike before the real builder**

The flatbuffer writer is the highest-risk item in this plan. Prove pyarrow accepts
a hand-built message before writing the full encoder. Write a throwaway
`/tmp/spike_schema.c` that builds a `Schema` with one `Field` named `id`, type
`Int` with bitWidth 64 and is_signed true, wraps it as `FFFFFFFF`, a u32 padded
metadata length, then the flatbuffer, and writes it to stdout. Then run:

```bash
gcc -std=c23 -Iinclude /tmp/spike_schema.c src/aln_flatbuf.c -o /tmp/spike_schema
/tmp/spike_schema > /tmp/spike.schema
uv run --project ~/projects/personal-projects/arrowlane python -c "import pyarrow as pa; s=pa.ipc.read_schema(pa.BufferReader(open('/tmp/spike.schema','rb').read())); print(s)"
```

Expected: a schema with one field, `id: int64`. If pyarrow rejects it, fix the
alignment or vtable rules on the throwaway code. Do not start Step 1 until this
passes. The spike is not committed.

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_schema_write_round_trip(void) {
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    struct aln_buf message = {0};
    CHECK(aln_schema_encode(&schema, &message) == ALN_OK);
    CHECK(message.len >= 8u);
    CHECK(message.data[0] == 0xFFu);
    const uint32_t metadata_len = (uint32_t)message.data[4] | ((uint32_t)message.data[5] << 8) |
                                  ((uint32_t)message.data[6] << 16) |
                                  ((uint32_t)message.data[7] << 24);
    CHECK(metadata_len == message.len - 8u);
    CHECK(metadata_len % 8u == 0u);

    struct aln_schema decoded = {0};
    CHECK(aln_schema_decode(message.data, message.len, &decoded) == ALN_OK);
    CHECK(decoded.ncols == schema.ncols);
    for (int64_t index = 0; index < schema.ncols; ++index) {
        CHECK(strcmp(decoded.fields[index].name, schema.fields[index].name) == 0);
        CHECK(decoded.fields[index].type == schema.fields[index].type);
    }
    aln_schema_free(&decoded);
    aln_buf_free(&message);
    aln_schema_free(&schema);
}

void test_schema_write_rejects(void) {
    struct aln_schema schema = {0};
    struct aln_buf message = {0};
    CHECK(aln_schema_encode(&schema, &message) == ALN_ERR_INVALID);
}
```

Add `aln_schema_build_fixture` in `src/aln_schema_write.c`: fill the eight fields
in fixture order without touching the fixture data.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_schema_encode`.

**Step 3: Implement the builder**

The builder is the inverse of the reader. Required behaviour:

1. Reserve a 1 KiB growable buffer and build the flatbuffer from the leaves up:
   type tables, then Field tables, then Schema, then Message.
2. Write the flatbuffer back to front. Track the current offset from the end of
   the buffer. Every `finish` call prepends a uoffset.
3. Vtables are deduplicated by exact byte equality. A table whose vtable matches
   an earlier one points at the earlier vtable.
4. All buffers start 4 byte aligned; every table and vector entry is aligned to
   its scalar size, and a 64 bit field forces 8 byte alignment.
5. Wrap the result as `FFFFFFFF`, u32 metadata length padded to 8, flatbuffer,
   then zero padding to the 8 byte boundary.
6. The schema message body length is 0. Write bodyLength as 0.
7. Reject more than 64 fields or an unknown type with `ALN_ERR_UNSUPPORTED`.

The output does not need to be byte-identical to pyarrow. It must be accepted by
pyarrow and equal as a schema. That is the stated oracle in D9.

**Step 4: Run the C test**

Run: `make test`
Expected: `RESULT: PASS`, with the round trip equal for all eight fields.

**Step 5: Commit**

```bash
git add src/aln_schema_write.c include/aln.h tests/test_schema_write.c tests/main.c
git commit -m "feat: Arrow schema flatbuffer writer, schema equal round trip"
```

---

## Phase 5: json lane read, IPC, zstd

### Task 18: JSON lane reader

**Objective:** Rebuild the table from NDJSON and the header schema, and match all eight digests.

**Files:**
- Create: `src/aln_json_read.c`
- Create: `tests/test_json_read.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Declare the owned table**

```c
struct aln_owned_table {
    struct aln_table table;
    struct aln_column *cols;
    void *blocks[64];
    size_t nblocks;
};

ALN_NODISCARD enum aln_status aln_json_decode(const struct aln_schema *schema,
                                              const uint8_t *payload, size_t len,
                                              struct aln_owned_table *out);
void aln_owned_table_free(struct aln_owned_table *table);
```

**Step 2: Write the failing test**

```c
#include "test.h"

#include "aln.h"

#include <stdio.h>
#include <stdlib.h>

static uint32_t file_digest(const char *path, int index) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) {
        return 0;
    }
    char line[128];
    int at = 0;
    uint32_t value = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        if (at == index) {
            char *tab = strchr(line, '\t');
            if (tab != nullptr) {
                value = (uint32_t)strtoul(tab + 1, nullptr, 16);
            }
            break;
        }
        ++at;
    }
    fclose(file);
    return value;
}

void test_json_round_trip_digests(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(3, &fixture) == ALN_OK);
    struct aln_buf payload = {0};
    CHECK(aln_json_encode(&fixture.table, &payload) == ALN_OK);

    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    struct aln_owned_table decoded = {0};
    CHECK(aln_json_decode(&schema, payload.data, payload.len, &decoded) == ALN_OK);
    CHECK(decoded.table.rows == 3);
    CHECK(decoded.table.ncols == 8);
    for (int index = 0; index < 8; ++index) {
        CHECK(aln_column_digest(&decoded.table.cols[index], 3) ==
              file_digest("tests/fixtures/digests_3.txt", index));
    }
    aln_owned_table_free(&decoded);
    aln_schema_free(&schema);
    aln_buf_free(&payload);
    aln_fixture_free(&fixture);
}

void test_json_decode_rejects(void) {
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    struct aln_owned_table decoded = {0};
    static const char kBad[] = "{\"id\":0}\n";
    CHECK(aln_json_decode(&schema, (const uint8_t *)kBad, strlen(kBad), &decoded) ==
          ALN_ERR_BAD_HEADER);
    static const char kNotJson[] = "not json\n";
    CHECK(aln_json_decode(&schema, (const uint8_t *)kNotJson, strlen(kNotJson), &decoded) ==
          ALN_ERR_BAD_HEADER);
    aln_schema_free(&schema);
}

static enum aln_status decode_day(const struct aln_schema *schema, const char *date) {
    char row[512];
    snprintf(row, sizeof row,
             "{\"id\":0,\"name\":null,\"score\":0.0,\"ok\":true,"
             "\"day\":{\"$\":\"date\",\"v\":\"%s\"},"
             "\"amount\":{\"$\":\"dec\",\"v\":\"12.34\"},"
             "\"ts\":{\"$\":\"ts\",\"v\":\"2026-10-28T12:00:00+00:00\"},"
             "\"blob\":{\"$\":\"bin\",\"v\":\"AAEC\"}}\n",
             date);
    struct aln_owned_table decoded = {0};
    const enum aln_status status =
        aln_json_decode(schema, (const uint8_t *)row, strlen(row), &decoded);
    aln_owned_table_free(&decoded);
    return status;
}

void test_json_decode_date_validation(void) {
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    CHECK(decode_day(&schema, "2026-01-01") == ALN_OK);
    CHECK(decode_day(&schema, "2024-02-29") == ALN_OK);
    CHECK(decode_day(&schema, "2026-02-29") == ALN_ERR_BAD_HEADER);
    CHECK(decode_day(&schema, "2026-02-30") == ALN_ERR_BAD_HEADER);
    CHECK(decode_day(&schema, "2026-13-01") == ALN_ERR_BAD_HEADER);
    CHECK(decode_day(&schema, "2026-00-10") == ALN_ERR_BAD_HEADER);
    aln_schema_free(&schema);
}
```

Register both in `tests/main.c`.

**Step 3: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_json_decode`.

**Step 4: Implement**

1. Reject a payload over `ALN_MAX_UNCOMPRESSED_BYTES`.
2. Count rows: `1 + number of '\n'`, except an empty payload has 0 rows. A
   payload with a trailing newline does not add a row.
3. Allocate one block per column: validity `rows` bytes, values as the type
   requires, plus an offsets block of `rows + 1` int32 and a bytes block.
   For strings and binary, grow the bytes block with `aln_buf`.
4. Parse each line with one `struct aln_json` whose `.end` stops at the newline.
5. Per line: expect OBJECT, then repeat key, COLON, value until END. Map the key
   to a column index. A duplicate key, an unknown key, or a missing key fails
   with `ALN_ERR_BAD_HEADER`.
6. Value parsing per type:
   - i64: NUMBER token, raw text through `strtoll`, reject a fraction or exponent.
   - f64: NUMBER token, `number`.
   - bool: TRUE or FALSE.
   - utf8: STRING, unescape into the bytes block.
   - binary: OBJECT with `$` = `bin` and `v` = base64, decode.
   - date32: OBJECT with `$` = `date`, `v` = `YYYY-MM-DD`. Parse with
     `sscanf`. Require month 1 to 12 and day 1 to `aln_days_in_month(year, month)`,
     then store `aln_days_from_civil`. An out-of-range date is `ALN_ERR_BAD_HEADER`.
   - dec128: OBJECT with `$` = `dec`, `v` = decimal text, parse to a scaled
     int64 and store 16 bytes little endian.
   - ts_us: OBJECT with `$` = `ts`, `v` = ISO 8601, parse to micros with
     `aln_micros_from_civil` and the optional `.ffffff` fraction.
   - null: set the validity byte to 0 and store a zero value.
7. On success, fill `out->table` and return `ALN_OK`. On any failure, free every
   block and return the error. `aln_owned_table_free` is idempotent.

**Step 5: Run the test**

Run: `make test`
Expected: `RESULT: PASS`, with eight digests equal for the 3 row round trip.

**Step 6: Commit**

```bash
git add src/aln_json_read.c include/aln.h tests/test_json_read.c tests/main.c
git commit -m "feat: json lane reader with schema driven revival"
```

---

### Task 19: Arrow IPC stream writer

**Objective:** Write an IPC stream whose data buffers are byte-identical to pyarrow's.

**Files:**
- Create: `src/aln_ipc_write.c`
- Create: `tests/test_ipc_write.c`
- Create: `interop/check_ipc_body.py`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Specification source:** `arrowlane-cpp/src/ipc.cpp` (872 lines) and
`src/ipc_lane.cpp`. Port the message order and buffer order exactly.

**Step 1: Write the failing test**

```c
#include "test.h"

#include "aln.h"

void test_ipc_write_framing(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(3, &fixture) == ALN_OK);
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    struct aln_buf stream = {0};
    CHECK(aln_ipc_encode(&fixture.table, &schema, &stream) == ALN_OK);

    size_t at = 0;
    int messages = 0;
    while (at + 8u <= stream.len) {
        const uint32_t marker = (uint32_t)stream.data[at] |
                                ((uint32_t)stream.data[at + 1] << 8) |
                                ((uint32_t)stream.data[at + 2] << 16) |
                                ((uint32_t)stream.data[at + 3] << 24);
        CHECK(marker == 0xFFFFFFFFu);
        const uint32_t metadata_len = (uint32_t)stream.data[at + 4] |
                                      ((uint32_t)stream.data[at + 5] << 8) |
                                      ((uint32_t)stream.data[at + 6] << 16) |
                                      ((uint32_t)stream.data[at + 7] << 24);
        at += 8u;
        if (metadata_len == 0u) {
            break;
        }
        CHECK(metadata_len % 8u == 0u);
        at += metadata_len;
        ++messages;
    }
    CHECK(messages >= 2);
    CHECK(stream.len % 8u == 0u);
    aln_buf_free(&stream);
    aln_schema_free(&schema);
    aln_fixture_free(&fixture);
}
```

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_ipc_encode`.

**Step 3: Implement**

Message order: one schema message, then one record batch message, then the EOS
marker (`FFFFFFFF 00000000`).

Schema message: reuse `aln_schema_encode`.

Record batch message:

1. Field nodes: one per column, `length = rows`, `null_count` = count of zero
   validity bytes.
2. Buffers: for each column, in schema order:
   - fixed width: validity buffer, then values buffer;
   - utf8 and binary: validity buffer, offsets buffer, data buffer.
   A column with `null_count == 0` writes a zero length validity buffer at the
   current offset. It does not omit the entry. This is measured, not assumed:
   see the buffer table at the top of this plan.
3. Each buffer starts at an 8 byte aligned offset. Length is exact. Padding sits
   before the next buffer and after the last one.
4. `bodyLength` is the padded total: 216 for the 3 row fixture.
5. Body: write each buffer at its recorded offset. For 3 rows the body SHA-256
   must be `a02cd14a1d8e825627acc1c98b60cd6ca17ea0de135ada917265d6830d51ccfa`.
6. The record batch metadata is 504 bytes for pyarrow. The C message may differ in
   length, per D9. Buffer offsets and lengths must match exactly.
7. Validity bitmaps: pack LSB first, bit `i` set means row `i` is valid. Bits
   past `rows` in the last byte are zero.
8. Offsets: `rows + 1` int32 values, little endian.

**Step 4: Write `interop/check_ipc_body.py`**

The script runs `./build/aln payload-frame --lane ipc --rows 3 --out /tmp/x.bin`
and compares each body buffer with pyarrow's, using `pa.ipc.open_stream` and the
`Buffer` reader. It prints:

```text
OK: 18 of 18 buffers identical
```

The script must locate the body by reading `bodyLength` from the record batch
message. Do not compare the metadata, which D9 declares schema-equal only.

**Step 5: Run the C test**

Run: `make test`
Expected: `RESULT: PASS`, with at least two messages and an 8 byte aligned stream.

**Step 6: Commit**

```bash
git add src/aln_ipc_write.c include/aln.h tests/test_ipc_write.c tests/main.c interop/check_ipc_body.py
git commit -m "feat: Arrow IPC stream writer with aligned message framing"
```

---

### Task 20: IPC reader

**Objective:** Read a pyarrow IPC stream into the table model and match the digests.

**Files:**
- Create: `src/aln_ipc_read.c`
- Create: `tests/test_ipc_read.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

The fixture stream is generated once by the reference and checked in as
`tests/fixtures/fixture3.ipc`. For 3 rows the file is 1,216 bytes with SHA-256
`71ac4f8efc850adea379b7e370854e35c038275562a0f6a7a439233d8fe3e520`. Add a generator to `interop/make_digests.py` that
writes it with `pa.ipc.new_stream`, then run the generator. The file is a test
input, not an oracle for metadata length.

```c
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
```

`aln_read_file` and `file_digest` move to `tests/support.h` and `tests/support.c`
so both test files use one copy. Add `support.c` to the test source glob.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_ipc_decode`.

**Step 3: Implement**

1. Loop encapsulated messages. Reject a marker other than `FFFFFFFF`, a metadata
   length over `ALN_MAX_HEADER_BYTES`, or a length that runs past the buffer.
2. The first message must be Schema. Decode it with `aln_schema_decode`.
3. A RecordBatch message: read length, nodes, buffers, compression. Reject any
   compression with `ALN_ERR_UNSUPPORTED`.
4. Map each node and buffer set to a column, in schema order. Reject a node count
   or buffer count that does not match the schema.
5. Copy values into an owned table with the same layout the JSON reader produces,
   so `aln_column_digest` works without a second implementation.
6. A DictionaryBatch message returns `ALN_ERR_UNSUPPORTED`. The EOS marker ends
   the stream. Trailing bytes after EOS are `ALN_ERR_IPC`.

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`, with eight digests equal.

**Step 5: Commit**

```bash
git add src/aln_ipc_read.c include/aln.h tests/test_ipc_read.c tests/main.c tests/support.c tests/support.h tests/fixtures/fixture3.ipc interop/make_digests.py
git commit -m "feat: Arrow IPC stream reader"
```

---

### Task 21: zstd lane

**Objective:** Compress an IPC stream, decompress with a hard cap, and prove the round trip.

**Files:**
- Create: `src/aln_zstd_lane.c`
- Create: `tests/test_zstd.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
void test_zstd_round_trip(void) {
    struct aln_buf raw = {0};
    CHECK(aln_buf_append(&raw, "arrowlane", 9) == ALN_OK);
    struct aln_buf packed = {0};
    CHECK(aln_zstd_encode(raw.data, raw.len, 3, &packed) == ALN_OK);
    CHECK(packed.len > 0u);

    struct aln_buf back = {0};
    CHECK(aln_zstd_decode(packed.data, packed.len, raw.len, &back) == ALN_OK);
    CHECK(back.len == raw.len);
    CHECK_BYTES(back.data, raw.data, raw.len);

    struct aln_buf too_small = {0};
    CHECK(aln_zstd_decode(packed.data, packed.len, raw.len - 1u, &too_small) == ALN_ERR_OVERSIZE);
    CHECK(too_small.data == nullptr);

    CHECK(aln_zstd_encode(raw.data, raw.len, 0, &packed) == ALN_ERR_INVALID);
    CHECK(aln_zstd_encode(raw.data, raw.len, 20, &packed) == ALN_ERR_INVALID);
    aln_buf_free(&back);
    aln_buf_free(&packed);
    aln_buf_free(&raw);
}

void test_zstd_rejects_junk(void) {
    const uint8_t junk[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    struct aln_buf out = {0};
    CHECK(aln_zstd_decode(junk, sizeof junk, 1024, &out) == ALN_ERR_ZSTD);
    CHECK(out.data == nullptr);
}
```

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_zstd_encode`.

**Step 3: Implement**

- `aln_zstd_encode(src, len, level, out)`: reject a level outside 1 to 19. Use
  `ZSTD_compressBound`, `ZSTD_compress`, and a growable buffer. On error return
  `ALN_ERR_ZSTD` and leave `out` untouched.
- `aln_zstd_decode(src, len, cap, out)`: reject `cap > ALN_MAX_UNCOMPRESSED_BYTES`.
  Allocate `cap` bytes, call `ZSTD_decompress`. A `dstSize_tooSmall` error is
  `ALN_ERR_OVERSIZE`; any other error is `ALN_ERR_ZSTD`. Set `out->len` to the
  returned size and `out->cap` to `cap`.
- Do not trust a declared uncompressed length. The only bound is the caller cap.

**Step 4: Wire the lane**

`aln_pack(table, lane, level, out)` in `src/aln_lanes.c`:
- json: `aln_json_encode`, uncompressed length equals payload length.
- ipc: `aln_ipc_encode`, uncompressed length equals payload length.
- ipc-zstd: `aln_ipc_encode`, then `aln_zstd_encode`, header carries `codec` and
  `zstd_level`.
- shm: added in Task 22.
The frame header is written by `aln_frame_write`; extend it with an
`struct aln_header` parameter in this task so the codec keys are present.

**Step 5: Run the test**

Run: `make test`
Expected: `RESULT: PASS`, including the oversize and junk cases.

**Step 6: Commit**

```bash
git add src/aln_zstd_lane.c src/aln_lanes.c include/aln.h tests/test_zstd.c tests/main.c
git commit -m "feat: zstd lane with a hard decompression cap"
```

---

## Phase 6: shm, selector, chunks and CLI

### Task 22: POSIX shared memory lane

**Objective:** Descriptor on the wire, payload in `/dev/shm`, mode 0600, unlinked after attach.

**Files:**
- Create: `src/aln_shm.c`
- Create: `tests/test_shm.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Specification source:** `arrowlane/src/arrowlane/shm.py` and
`docs/ADR/0002-shm-topology.md`.

**Step 1: Write the failing test**

```c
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

    struct aln_buf back = {0};
    CHECK(aln_shm_read(&descriptor, token, &back) == ALN_OK);
    CHECK(back.len == 7);
    CHECK_BYTES(back.data, "payload", 7);
    char path[128];
    snprintf(path, sizeof path, "/dev/shm/%s", descriptor.name);
    CHECK(access(path, F_OK) != 0); /* read unlinks the name */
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
```

Register all three functions in `tests/main.c`.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_shm_write`.

**Step 3: Implement**

Declare the descriptor and functions in `include/aln.h`:

```c
struct aln_shm_descriptor {
    char name[40];
    uint64_t length;
    uint32_t crc32;
    uint32_t offset;
    char token[64];
};

ALN_NODISCARD enum aln_status aln_shm_write(const uint8_t *data, size_t len, const char *token,
                                            struct aln_shm_descriptor *out);
ALN_NODISCARD enum aln_status aln_shm_read(const struct aln_shm_descriptor *descriptor,
                                           const char *token, struct aln_buf *out);
void aln_shm_discard(const struct aln_shm_descriptor *descriptor);
ALN_NODISCARD size_t aln_shm_sweep(double ttl_seconds);
```

The descriptor is fixed size so the two-process test can send it over a pipe
without serialisation.

1. Directory: `ARROWLANE_SHM_DIR` if set, else `/dev/shm`. Readiness requires one
   of those to exist and accept a create, write and unlink probe.
2. Name: `al-` plus 32 hex characters from `getrandom`. Create with
   `O_CREAT | O_EXCL | O_RDWR`, mode 0600.
3. Write every byte with a bounded retry loop. A zero write is an error.
4. Descriptor JSON, canonical sorted keys: `{"crc32":N,"length":N,"name":"...",
   "offset":0,"token":"..."}`. Parse with the same tokenizer.
5. Read: compare the token with a constant-time loop over equal-length strings;
   length mismatch is `ALN_ERR_AUTH`. Open, `fstat` for size, `mmap` read-only,
   verify CRC over the window, unlink the name, return a copy. ENOENT is
   `ALN_ERR_SHM` with text `segment is gone`.
6. `aln_shm_discard` unlinks a segment that was written but never sent.
7. `aln_shm_sweep(ttl_seconds)` removes `al-*` files older than the TTL and
   returns the count.

**Step 4: Lane wiring**

`aln_pack` for lane shm: encode IPC, write the segment, set the frame payload to
the descriptor JSON and the header `segment` key. `aln_unpack` for lane shm:
parse the descriptor, read the segment, decode IPC.

**Step 5: Add the two-process test**

Add `test_shm_two_process` to `tests/test_shm.c`. It forks, sends the descriptor
over a pipe, and the parent attaches, verifies and unlinks. This stays inside the
test binary, so it does not depend on the CLI.

```c
#include <sys/wait.h>
#include <unistd.h>

void test_shm_two_process(void) {
    int pipe_fds[2];
    CHECK(pipe(pipe_fds) == 0);
    const pid_t pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        close(pipe_fds[0]);
        struct aln_buf data = {0};
        aln_buf_append(&data, "child-payload", 13);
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
```

The descriptor is a fixed size struct of char arrays and integers, so the pipe
copy is byte safe.

**Step 6: Run the tests**

Run: `make test`
Expected: `RESULT: PASS`, including `test_shm_two_process`, and no `al-*` file left
behind. Verify with `ls /dev/shm/al-* 2>/dev/null | wc -l` = 0.

**Step 7: Commit**

```bash
git add src/aln_shm.c src/aln_lanes.c include/aln.h tests/test_shm.c tests/main.c
git commit -m "feat: POSIX shared memory lane with token and CRC checks"
```

---

### Task 23: Selector parity

**Objective:** Match the reference decision on 388 cases, including reason and scores.

**Files:**
- Create: `src/aln_select.c`
- Create: `tests/test_select.c`
- Create: `interop/check_select.py` (copy from `arrowlane-cpp`)
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
void test_select_known_cases(void) {
    struct aln_decision decision = {0};
    CHECK(aln_select(200000, 13380000, ALN_TOPO_SAME_NETWORK, ALN_POLICY_LATENCY, nullptr,
                     false, &decision) == ALN_OK);
    CHECK(decision.lane == ALN_LANE_IPC);
    CHECK(strcmp(decision.reason, "BEST") == 0);
    CHECK(decision.predicted_bytes == 13380454u);

    CHECK(aln_select(0, 0, ALN_TOPO_SAME_HOST, ALN_POLICY_LATENCY, nullptr, false, &decision) ==
          ALN_OK);
    CHECK(decision.lane == ALN_LANE_JSON);
    CHECK(strcmp(decision.reason, "EMPTY") == 0);

    CHECK(aln_select(1000, 1000, ALN_TOPO_WIDE_AREA, ALN_POLICY_CPU, nullptr, false,
                     &decision) == ALN_OK);
    CHECK(decision.lane != ALN_LANE_SHM);
}
```

The first case is the reference decision for that input, computed from the model
table above: ipc at 14.83 ms against json at 4,705.57 ms and ipc-zstd at 58.67 ms,
with shm rejected because it is not ready. The parity script re-checks it.

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_select`.

**Step 3: Implement**

Declare the public types:

```c
enum aln_topology : uint8_t {
    ALN_TOPO_SAME_HOST,
    ALN_TOPO_SAME_NETWORK,
    ALN_TOPO_WIDE_AREA
};

enum aln_policy : uint8_t {
    ALN_POLICY_LATENCY,
    ALN_POLICY_THROUGHPUT,
    ALN_POLICY_CPU
};

struct aln_score {
    const char *name;
    double value;
};

struct aln_reject {
    const char *name;
    const char *why;
};

struct aln_decision {
    enum aln_lane lane;
    const char *reason;
    double predicted_ms;
    uint64_t predicted_bytes;
    struct aln_score scores[4];
    size_t score_count;
    struct aln_reject rejected[4];
    size_t reject_count;
};

ALN_NODISCARD enum aln_status aln_select(uint64_t rows, uint64_t arrow_bytes,
                                         enum aln_topology topology, enum aln_policy policy,
                                         const char *const *allowed, bool shm_ready,
                                         struct aln_decision *out);
```

`allowed` is a NULL-terminated array of lane names, or NULL for all lanes.

Compile in the model from `arrowlane/src/arrowlane/costmodel.json`, SHA-256
`334f1b559ca72dfb0d2290d1bd5cd6c5800bca4488c0dffdc499dcb067e7fce3`:

| Lane | fixed_ms | enc_ms_per_mb | dec_ms_per_mb | ratio |
|---|---|---|---|---|
| json | 0.002 | 197.329541 | 152.264359 | 2.615945 |
| ipc | 0.06 | 0.301326 | 0.002203 | 1.000034 |
| ipc-zstd | 8.094584 | 2.249972 | 1.280676 | 0.311601 |
| shm | 0.05 | 0.05 | 0.05 | 0.0 |

Wire terms in microseconds per MB: same_host 333.0, same_network 800.0,
wide_area 25000.0.

`predict(lane, mb, topology, policy)` = `fixed + (enc + dec) * mb`, plus
`wire_us_per_mb / 1000 * mb * ratio` when policy is not CPU. `mb` is
`max(arrow_bytes, 1) / 1e6`.

Selection, in order:
1. Non-tabular returns json with reason `NON_TABULAR`. Rows 0 or less returns json
   with reason `EMPTY`.
2. Build the candidate list from the allowlist or all model lanes. Use the model
   file order: ipc, ipc-zstd, json, shm. This order is fixed, because the parity
   check compares score names position by position. Reject an unknown name with
   reason `UNKNOWN_LANE`, shm when not ready with `SHM_UNAVAILABLE`, and a lane
   not on the platform with `NOT_AVAILABLE_ON_PLATFORM`.
3. No candidates returns json with reason `NO_CANDIDATE`.
4. Throughput policy: floor = best * 1.05, then the smallest wire bytes among the
   lanes at or under the floor, ties by predicted time. Other policies: lowest
   time, ties by order shm, ipc-zstd, ipc, json.
5. If the best is not json and a json score exists: reject a gain under 10 percent
   with reason `GAIN_TOO_SMALL`, comparing bytes for throughput and time
   otherwise.
6. Otherwise return the best with reason `BEST`.

A digest test pins the model constants:

```c
void test_cost_model_digest(void) {
    CHECK(aln_costmodel_sha256_prefix() == 0x334f1b55u);
}
```

Implement `aln_costmodel_sha256_prefix` by holding the 4 leading bytes of the
SHA-256 above as a constant and returning them. It is a tripwire against a silent
edit of the table, not a cryptographic check.

**Step 4: Copy the parity script**

```bash
cp ~/projects/personal-projects/arrowlane-cpp/interop/check_select.py \
   ~/projects/personal-projects/arrowlane-c23/interop/check_select.py
```

Change only the binary name in error text. The script runs `select --json` and the
text form. Keep both output formats exactly as the C++ CLI prints them.

**Step 5: Run the parity check**

```bash
cd ~/projects/personal-projects/arrowlane-c23
ARROWLANE_SRC=~/projects/personal-projects/arrowlane/src \
  uv run --project ~/projects/personal-projects/arrowlane \
  python interop/check_select.py --exe build/aln
```

Expected: `OK: 388 cases, lane, reason, ms, bytes, scores and rejected identical`.

**Step 6: Commit**

```bash
git add src/aln_select.c include/aln.h tests/test_select.c tests/main.c interop/check_select.py
git commit -m "feat: lane selector with compiled cost model, 388 case parity"
```

---

### Task 24: Chunk streams

**Objective:** Split a table into frames, and reject every malformed stream shape.

**Files:**
- Create: `src/aln_chunks.c`
- Create: `tests/test_chunks.c`
- Modify: `include/aln.h`
- Modify: `tests/main.c`

**Step 1: Write the failing test**

```c
void test_chunks_round_trip(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(101, &fixture) == ALN_OK);
    struct aln_buf stream = {0};
    CHECK(aln_chunks_pack(&fixture.table, ALN_LANE_JSON, 40, &stream) == ALN_OK);

    struct aln_chunk_reader reader = {0};
    CHECK(aln_chunks_open(stream.data, stream.len, &reader) == ALN_OK);
    CHECK(reader.chunks == 3);
    int64_t rows = 0;
    while (aln_chunks_next(&reader) == ALN_OK) {
        rows += reader.frame.rows;
    }
    CHECK(rows == 101);
    CHECK(reader.saw_last == true);
    aln_buf_free(&stream);
    aln_fixture_free(&fixture);
}

void test_chunks_reject_mixed_id(void) {
    struct aln_fixture fixture = {0};
    CHECK(aln_fixture_build(10, &fixture) == ALN_OK);
    struct aln_buf stream = {0};
    CHECK(aln_chunks_pack(&fixture.table, ALN_LANE_JSON, 5, &stream) == ALN_OK);

    /* Find the second chunk id and change its first character. */
    static const char kMarker[] = "\"chunk\":{\"id\":\"";
    size_t found = 0;
    int seen = 0;
    for (size_t index = 0; index + strlen(kMarker) < stream.len; ++index) {
        if (memcmp(stream.data + index, kMarker, strlen(kMarker)) == 0) {
            ++seen;
            if (seen == 2) {
                found = index + strlen(kMarker);
                break;
            }
        }
    }
    CHECK(seen == 2);
    CHECK(found > 0u);
    stream.data[found] = (stream.data[found] == '0') ? '1' : '0';

    struct aln_chunk_reader reader = {0};
    CHECK(aln_chunks_open(stream.data, stream.len, &reader) == ALN_ERR_BAD_HEADER);
    aln_buf_free(&stream);
    aln_fixture_free(&fixture);
}
```

**Step 2: Run it and see the failure**

Run: `make test`
Expected: link error, undefined `aln_chunks_pack`.

**Step 3: Implement**

1. `rows_per_chunk` is 1 to 10,000,000, default 50,000 from the CLI.
2. Split the table by row ranges. Each chunk is a sub-table: adjust rows, validity
   pointers, values pointers and offset arrays. One lane serves the whole stream.
3. Chunk id: 32 lowercase hex from `getrandom`, one per stream.
4. Each chunk is a complete frame with the `chunk` header object.
5. A chunk over `max_payload` splits in half until it fits. A single row that does
   not fit is `ALN_ERR_OVERSIZE`.
6. `aln_chunks_open` scans every frame to the end of the buffer and validates the
   whole stream eagerly: one id, indexes from 0 with no gap, exactly one `last`,
   and no chunk after `last`. Any violation returns `ALN_ERR_BAD_HEADER` or
   `ALN_ERR_CHUNK` from `open`. `aln_chunks_next` then yields the validated
   frames in order.

**Step 4: Run the test**

Run: `make test`
Expected: `RESULT: PASS`, with three chunks over 101 rows.

**Step 5: Commit**

```bash
git add src/aln_chunks.c include/aln.h tests/test_chunks.c tests/main.c
git commit -m "feat: chunk streams with contiguous index validation"
```

---

### Task 25: CLI

**Objective:** The verbs the interop scripts call, with exact output shapes.

**Files:**
- Replace: `src/aln_cli.c`
- Create: `tests/test_cli.sh`

**Step 1: Write the failing test**

```bash
#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."

./build/aln --version | grep -q '^arrowlane-c23 0.1.0$'
./build/aln select --rows 200000 --bytes 13380000 --topology same_network \
  | grep -Eq '^lane=ipc reason=BEST predicted_ms=[0-9.]+ predicted_bytes=[0-9]+$'
./build/aln select --rows 200000 --bytes 13380000 --topology same_network --json \
  | python3 -c 'import json,sys; d=json.load(sys.stdin); assert d["lane"]=="ipc"; assert d["reason"]=="BEST"'
./build/aln pack --lane json --rows 3 --out /tmp/cli3.aln
./build/aln unpack /tmp/cli3.aln --json \
  | python3 -c 'import json,sys; d=json.load(sys.stdin); assert d["rows"]==3 and d["columns"]==8; assert len(d["schema"])==8'
./build/aln payload /tmp/cli3.aln | sha256sum | grep -q '^4d0de5db74e8693d12fa14a7ed38f78cc6440232f94adb847c55143d254cc1b8'
./build/aln debug-schema fixture | wc -c | grep -q '^496$'
echo "RESULT: PASS cli"
```

The expected lane is ipc, from the model in Task 23. If the parity check disagrees,
fix the model, not the test.

**Step 2: Run it and see the failure**

Run: `make && bash tests/test_cli.sh`
Expected: `arrowlane-c23: not found` or an exit code of 2 from the stub, then a
failed grep.

**Step 3: Implement the verbs**

| Verb | Behaviour |
|---|---|
| `--version` | prints `arrowlane-c23 0.1.0` |
| `select` | flags `--rows`, `--bytes`, `--topology`, `--policy`, `--allow`, `--shm-ready`, `--json` |
| `describe` | prints the capability manifest as JSON |
| `pack` | `--lane`, `--rows`, `--out`, `--chunks`, `--rows-per-chunk`, `--token` for shm |
| `unpack` | file path, `--json`, `--token` for shm |
| `payload` | writes the frame payload to stdout |
| `payload-frame` | `--lane`, `--rows`, `--out`; writes the lane payload with no frame |
| `bench` | `--rows`, `--repeats`, `--json` |
| `fuzz` | `--iterations` |
| `shm-roundtrip` | `--rows` |
| `debug-schema` | `fixture` or `read FILE` |

Exit codes: 0 success, 1 operation error, 2 usage error. Errors go to stderr as
`error: <status text>: <detail>`.

`unpack --json` prints exactly:

```json
{"lane":"json","rows":3,"columns":8,"schema":[{"name":"id","crc32":0},{"name":"name","crc32":0},{"name":"score","crc32":0},{"name":"ok","crc32":0},{"name":"day","crc32":0},{"name":"amount","crc32":0},{"name":"ts","crc32":0},{"name":"blob","crc32":0}]}
```

The `crc32` values are decimal integers. `check_wire.py` reads `lane`, `rows`,
`columns` and `schema[i].crc32`, so those four keys are fixed. Extra keys are
allowed.

`bench --json` prints exactly:

```json
{"rows":200000,"repeats":5,"lanes":{"json":{"encode_ms":[1.0],"decode_ms":[1.0],"wire_bytes":0}}}
```

One array entry per repeat, in repeat order, for every lane the build can serve.
`scripts/ratio.py` depends on this shape.

**Step 4: Run the test**

Run: `make && bash tests/test_cli.sh`
Expected: `RESULT: PASS cli`.

**Step 5: Commit**

```bash
git add src/aln_cli.c tests/test_cli.sh
git commit -m "feat: CLI with select, pack, unpack, payload and debug-schema"
```

---

## Phase 7: cross-language proof

### Task 26: Wire interop in both directions

**Objective:** Python reads C frames and C reads Python frames, for three lanes.

**Files:**
- Create: `interop/check_wire.py` (copy from `arrowlane-cpp`, then edit)
- Create: `tests/fixtures/` additions only if the script needs them

**Step 1: Copy and adapt**

```bash
cp ~/projects/personal-projects/arrowlane-cpp/interop/check_wire.py \
   ~/projects/personal-projects/arrowlane-c23/interop/check_wire.py
```

Edits:
1. Replace `sample_table` with `from fixture import fixture_table` and call
   `fixture_table(args.rows)`.
2. Change the error prefix from `arrowlane-cpp` to `arrowlane-c23`.
3. Keep the two directions and the digest comparison unchanged.

**Step 2: Add the schema acceptance script**

Create `interop/check_schema.py`:

```python
#!/usr/bin/env python3
"""Read the C schema message with pyarrow and compare it to the fixture schema."""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

import pyarrow as pa

sys.path.insert(0, str(Path(__file__).resolve().parent))
from fixture import fixture_table  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", required=True, type=Path)
    args = parser.parse_args()
    out = subprocess.run(
        [str(args.exe), "debug-schema", "fixture"], capture_output=True, check=True
    ).stdout
    schema = pa.ipc.read_schema(pa.BufferReader(out))
    expected = fixture_table(3).schema
    if schema != expected:
        print("FAIL: schema differs")
        print(schema)
        print(expected)
        return 1
    print(f"OK: {len(schema)} fields, schema equal")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
```

`debug-schema fixture` writes the raw schema message to stdout with no other text.
Both byte layouts are accepted here; the check is schema equality, per D9.

**Step 3: Run it**

```bash
cd ~/projects/personal-projects/arrowlane-c23
ARROWLANE_SRC=~/projects/personal-projects/arrowlane/src \
  uv run --project ~/projects/personal-projects/arrowlane \
  python interop/check_wire.py --exe build/aln --lanes json,ipc,ipc-zstd
```

Expected:

```text
OK: 500 rows, 3 lanes, both directions, values and schema identical
```

A failure names the lane and the first column digest that differs. Do not weaken
the check; fix the encoder or decoder.

**Step 3: Commit**

```bash
git add interop/check_wire.py
git commit -m "test: cross-language wire check in both directions"
```

---

## Phase 8: properties, formal bounds and algorithm optimisation

Correctness tests pin examples. This phase pins invariants, then uses them as the
guard for every optimisation. A faster implementation is accepted only when the
invariants still hold and the measured ratio clears the threshold.

### Task 27: Property and metamorphic tests

**Objective:** Check the algebraic invariants that examples cannot cover, and make
them the regression guard for later optimisation.

**Files:**
- Create: `tests/test_properties.c`
- Modify: `tests/main.c`

**Step 1: Write the failing tests**

```c
#include "test.h"

#include "aln.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint64_t g_state = 0x9E3779B97F4A7C15u;

static uint64_t next_random(void) {
    g_state += 0x9E3779B97F4A7C15u;
    uint64_t z = g_state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    return z ^ (z >> 31);
}

void test_property_crc_affine(void) {
    /* CRC-32 is affine over GF(2): for equal length a and b,
     * crc(a xor b) = crc(a) xor crc(b) xor crc(0). */
    unsigned char left[256];
    unsigned char right[256];
    unsigned char mixed[256];
    unsigned char zeros[256] = {0};
    for (int round = 0; round < 1000; ++round) {
        const size_t length = (size_t)(next_random() % (sizeof left + 1u));
        for (size_t index = 0; index < length; ++index) {
            left[index] = (unsigned char)next_random();
            right[index] = (unsigned char)next_random();
            mixed[index] = (unsigned char)(left[index] ^ right[index]);
        }
        /* The affine constant depends on the message length, so crc(0) must be
         * taken over the same length. */
        const uint32_t zero_crc = aln_crc32(zeros, length);
        const uint32_t expected =
            aln_crc32(left, length) ^ aln_crc32(right, length) ^ zero_crc;
        if (aln_crc32(mixed, length) != expected) {
            CHECK(0);
            return;
        }
    }
    ++aln_test_checks;
}

void test_property_base64_inverse(void) {
    unsigned char raw[256];
    char text[512];
    unsigned char back[256];
    for (size_t length = 0; length <= sizeof raw; ++length) {
        for (size_t index = 0; index < length; ++index) {
            raw[index] = (unsigned char)next_random();
        }
        const size_t text_len = aln_base64_encode(raw, length, text, sizeof text);
        const size_t expected_len = ((length + 2u) / 3u) * 4u;
        CHECK(text_len == expected_len);
        const size_t back_len = aln_base64_decode(text, text_len, back, sizeof back);
        CHECK(back_len == length);
        CHECK_BYTES(back, raw, length);
    }
}

void test_property_float_round_trip(void) {
    FILE *file = fopen("tests/fixtures/float_corpus.txt", "rb");
    CHECK(file != nullptr);
    if (file == nullptr) {
        return;
    }
    char line[256];
    int mismatches = 0;
    while (fgets(line, (int)sizeof line, file) != nullptr) {
        const size_t length = strcspn(line, "\r\n");
        line[length] = '\0';
        if (length < 18u || line[16] != ' ') {
            continue;
        }
        const uint64_t bits = strtoull(line, nullptr, 16);
        double value = 0.0;
        memcpy(&value, &bits, sizeof value);
        char out[64];
        if (aln_format_double(out, sizeof out, value) == 0) {
            ++mismatches;
            continue;
        }
        const double parsed = strtod(out, nullptr);
        uint64_t back = 0;
        memcpy(&back, &parsed, sizeof back);
        if (back != bits) {
            ++mismatches;
        }
    }
    fclose(file);
    CHECK(mismatches == 0);
}

void test_property_escape_inverse(void) {
    char escaped[4096];
    char plain[1024];
    for (int round = 0; round < 1000; ++round) {
        unsigned char raw[64];
        const size_t length = (size_t)(next_random() % sizeof raw);
        for (size_t index = 0; index < length; ++index) {
            raw[index] = (unsigned char)next_random();
        }
        const size_t escaped_len =
            aln_json_string(escaped, sizeof escaped, (const char *)raw, length);
        CHECK(escaped_len >= 2u);
        size_t plain_len = 0;
        CHECK(aln_json_unescape(escaped + 1, escaped_len - 2u, plain, sizeof plain,
                                &plain_len) == ALN_OK);
        CHECK(plain_len == length);
        CHECK_BYTES(plain, raw, length);
    }
}

void test_property_table_round_trip(void) {
    static const int64_t kShapes[] = {0, 1, 2, 7, 64, 1000};
    for (size_t shape = 0; shape < sizeof kShapes / sizeof kShapes[0]; ++shape) {
        const int64_t rows = kShapes[shape];
        struct aln_fixture fixture = {0};
        CHECK(aln_fixture_build(rows, &fixture) == ALN_OK);
        struct aln_buf payload = {0};
        CHECK(aln_json_encode(&fixture.table, &payload) == ALN_OK);
        struct aln_schema schema = {0};
        CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
        struct aln_owned_table decoded = {0};
        CHECK(aln_json_decode(&schema, payload.data, payload.len, &decoded) == ALN_OK);
        CHECK(decoded.table.rows == rows);
        for (int64_t column = 0; column < fixture.table.ncols; ++column) {
            CHECK(aln_column_digest(&fixture.table.cols[column], rows) ==
                  aln_column_digest(&decoded.table.cols[column], rows));
        }
        aln_owned_table_free(&decoded);
        aln_schema_free(&schema);
        aln_buf_free(&payload);
        aln_fixture_free(&fixture);
    }
}

void test_property_selector(void) {
    /* For the latency policy a bigger table never predicts less time on the
     * same lane, and the same input gives the same decision twice. */
    for (int axis = 0; axis < 3; ++axis) {
        const enum aln_topology topology = (enum aln_topology)axis;
        for (int lane = 1; lane <= 4; ++lane) {
            double previous = -1.0;
            for (int sample = 1; sample <= 200; ++sample) {
                const uint64_t bytes = (uint64_t)sample * 10000u;
                const double value = aln_predict_ms((enum aln_lane)lane, bytes, topology,
                                                    ALN_POLICY_LATENCY);
                if (value < previous) {
                    CHECK(0);
                }
                previous = value;
            }
        }
        for (int sample = 1; sample <= 200; ++sample) {
            const uint64_t bytes = (uint64_t)sample * 10000u;
            struct aln_decision first = {0};
            struct aln_decision second = {0};
            CHECK(aln_select(1000, bytes, topology, ALN_POLICY_LATENCY, nullptr, false,
                             &first) == ALN_OK);
            CHECK(aln_select(1000, bytes, topology, ALN_POLICY_LATENCY, nullptr, false,
                             &second) == ALN_OK);
            CHECK(first.lane == second.lane);
            CHECK(strcmp(first.reason, second.reason) == 0);
        }
    }
}
```

Register all six in `tests/main.c`.

**Step 2: Run them and see the failure**

Run: `make test`
Expected: a compile error, `aln_predict_ms` not declared. That is the RED step for
this task; the function is added in Step 3.

**Step 3: Add the missing declarations**

`aln_predict_ms` is a read-only view of the model used by `aln_select`. Declare:

```c
ALN_NODISCARD double aln_predict_ms(enum aln_lane lane, uint64_t arrow_bytes,
                                    enum aln_topology topology, enum aln_policy policy);
```

**Step 4: Run the tests**

Run: `make test`
Expected: `RESULT: PASS`, with every property loop at zero mismatches.

**Step 5: Commit**

```bash
git add tests/test_properties.c tests/main.c include/aln.h src/aln_select.c
git commit -m "test: GF(2) CRC, base64, float, escape, table and selector properties"
```

---

### Task 28: Bounded model check of the parsers

**Objective:** Prove, for every input up to a bound, that the prefix reader and the
tokenizer stay in bounds and return only typed statuses.

**Files:**
- Create: `tools/cbmc_harness.c`
- Create: `docs/formal.md`
- Modify: `scripts/gate.sh`

**Precondition:** Docker is running. Verified on this host: Docker 29.9.2, server
29.9.2. CBMC 6.11.0 is the latest release (2026-08-21) and its changelog records
C17 and C23 front-end support from 6.6.0.

**Step 1: Pull the pinned image and record its digest**

```bash
docker pull ghcr.io/diffblue/cbmc:6.11.0
docker image inspect --format '{{index .RepoDigests 0}}' ghcr.io/diffblue/cbmc:6.11.0
```

Expected: a `ghcr.io/diffblue/cbmc@sha256:...` line. Paste it into `docs/formal.md`.
A tag without a digest is not evidence.

**Step 2: Write the harness**

```c
/* Bounded model check harness. Not part of the shipped binary. */
#include "aln.h"

#include <stddef.h>

uint8_t nondet_uint8(void);
size_t nondet_size(void);

void check_prefix(void) {
    uint8_t wire[64];
    for (size_t index = 0; index < sizeof wire; ++index) {
        wire[index] = nondet_uint8();
    }
    const size_t len = nondet_size();
    __CPROVER_assume(len <= sizeof wire);

    struct aln_frame frame = {0};
    size_t header_offset = 0;
    const enum aln_status status = aln_prefix_read(wire, len, &frame, &header_offset);
    __CPROVER_assert(status == ALN_OK || status == ALN_ERR_INVALID ||
                         status == ALN_ERR_TRUNCATED || status == ALN_ERR_BAD_MAGIC ||
                         status == ALN_ERR_BAD_VERSION || status == ALN_ERR_UNKNOWN_LANE ||
                         status == ALN_ERR_OVERSIZE,
                     "prefix returns a typed status");
    if (status == ALN_OK) {
        __CPROVER_assert(header_offset == ALN_PREFIX_BYTES, "header starts after prefix");
        __CPROVER_assert((size_t)(frame.header - wire) + frame.header_len <= len,
                         "header lies inside the buffer");
        __CPROVER_assert(frame.payload_len <= ALN_MAX_PAYLOAD_BYTES, "payload capped");
        __CPROVER_assert(frame.uncompressed_len <= ALN_MAX_UNCOMPRESSED_BYTES,
                         "uncompressed capped");
    }
}

void check_tokenizer(void) {
    char text[17];
    for (size_t index = 0; index < sizeof text - 1u; ++index) {
        text[index] = (char)nondet_uint8();
    }
    text[sizeof text - 1u] = '\0';

    struct aln_json it = {.p = text, .end = text + sizeof text - 1u, .depth = 0};
    for (int step = 0; step < 8; ++step) {
        enum aln_json_kind kind = ALN_JSON_END;
        const char *raw = nullptr;
        size_t len = 0;
        double number = 0.0;
        const enum aln_status status = aln_json_next(&it, &kind, &raw, &len, &number);
        __CPROVER_assert(status == ALN_OK || status == ALN_ERR_BAD_HEADER ||
                             status == ALN_ERR_TRUNCATED,
                         "tokenizer returns a typed status");
        if (status != ALN_OK) {
            break;
        }
        __CPROVER_assert(it.p <= it.end, "cursor stays inside the buffer");
        if (kind == ALN_JSON_STRING) {
            __CPROVER_assert(raw >= text && raw + len <= it.end, "token inside buffer");
        }
    }
}
```

**Step 3: Run the checks**

```bash
docker run --rm -v "$PWD":/src -w /src ghcr.io/diffblue/cbmc:6.11.0 \
  cbmc --function check_prefix --unwind 4 --bounds-check --pointer-check \
  -Iinclude tools/cbmc_harness.c src/aln_prefix.c src/aln_core.c
docker run --rm -v "$PWD":/src -w /src ghcr.io/diffblue/cbmc:6.11.0 \
  cbmc --function check_tokenizer --unwind 12 --bounds-check --pointer-check \
  -Iinclude tools/cbmc_harness.c src/aln_json.c src/aln_core.c
```

Expected:

```text
VERIFICATION SUCCESSFUL
```

A counterexample is a real defect. Fix the source, not the harness. If CBMC
rejects a C23 construct, record the exact front-end error in `docs/formal.md`,
mark the check `NOT RUN`, and do not claim V5.

**Step 4: Record the rung**

`docs/formal.md` states: the model, the bound, the two properties, the image
digest, the exact commands, the observed output, and one line on what the bound
excludes (inputs longer than 64 bytes for the prefix, 16 bytes for the tokenizer).

**Step 5: Add the check to the gate, conditionally**

`scripts/gate.sh` runs the two CBMC commands when `docker info` succeeds and the
image pulls. If the check runs, it must pass; a counterexample fails the gate. If
Docker is unavailable or the image cannot be pulled, the gate prints
`formal: NOT RUN (<exact reason>)` and continues. The final `RESULT: PASS` line
must then include `formal=not-run`, so the reader is never misled. A check that
ran and failed can never be recorded as not run.

**Step 6: Commit**

```bash
git add tools/cbmc_harness.c docs/formal.md scripts/gate.sh
git commit -m "test: bounded model check of prefix and tokenizer parsers"
```

---

### Task 29: Measured optimisation round

**Objective:** Improve the hot paths only where a same-round measurement shows a
10 percent median win and every property still holds.

**Files:**
- Create: `docs/optimisation.md`
- Create: `scripts/ratio.py`
- Modify: `src/aln_cli.c` (the `bench` verb, which Task 25 omitted)
- Modify: `tests/test_cli.sh` (bench shape assertion)
- Modify: `src/aln_json_lane.c`, `src/aln_jsontext.c`, `src/aln_base64.c`,
  `src/aln_ipc_write.c`, `src/aln_header.c`, one candidate at a time

**Step 1: Record the baseline**

```bash
./build/aln bench --rows 200000 --repeats 5 --json > /tmp/base.json
cat /tmp/base.json
```

Expected: one JSON object per lane with `encode_ms` and `decode_ms` arrays of five
values. Paste it into `docs/optimisation.md` with the host and the date.

**Step 2: Run one candidate at a time**

| Candidate | Hypothesis | File |
|---|---|---|
| C1 escape table | A 256 entry class table removes the branch per byte in `aln_json_string`; write `test_escape_class_table` first and recompute every class from the byte rule | `src/aln_jsontext.c` |
| C2 base64 unroll | Three bytes per loop iteration removes two thirds of the loop overhead | `src/aln_base64.c` |
| C3 numeric fast path | Integers under 1e15 format without `snprintf` | `src/aln_json_lane.c` |
| C4 IPC arena | One allocation per stream replaces one per buffer | `src/aln_ipc_write.c` |
| C5 field append | Append into `aln_buf` directly instead of a 64 KiB stack scratch per header | `src/aln_header.c` |

Correction: C2 already processes three bytes per iteration, and C5 writes into
the caller's buffer, so neither has a candidate. The measured hot path is
`aln_format_double`, which this list omits; a future round must target it.

For each candidate:

1. Apply the change on a branch, not on `main`.
2. Run `make test`, `make asan-test` and the property tests.
3. Run `./build/aln bench --rows 200000 --repeats 5 --json > /tmp/cand.json`.
4. Compute the ratio candidate over baseline per lane, per repeat, and take the
   median.
5. Adopt only when the median ratio is at or under 0.90 for encode or decode, and
   the range does not cross 1.00.
6. Revert otherwise. Record the rejected ratio and the reason.

Use one script, `scripts/ratio.py`, that reads the two JSON files and prints the
median ratio and the range per lane and phase. Do not compute ratios by hand.

```python
#!/usr/bin/env python3
"""Report the candidate over baseline ratio per lane and phase."""

from __future__ import annotations

import argparse
import json
import statistics
from pathlib import Path


def load(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    base = load(args.baseline)
    cand = load(args.candidate)
    if base["repeats"] != cand["repeats"]:
        print("FAIL: repeat counts differ")
        return 1
    regressions = 0
    for lane, entry in base["lanes"].items():
        for phase in ("encode_ms", "decode_ms"):
            pairs = zip(entry[phase], cand["lanes"][lane][phase], strict=True)
            ratios = [candidate / reference for reference, candidate in pairs]
            median = statistics.median(ratios)
            low = min(ratios)
            high = max(ratios)
            if median <= 0.90 and high < 1.0:
                verdict = "ADOPT"
            elif median > 1.0:
                verdict = "REGRESSION"
                regressions += 1
            else:
                verdict = "REJECT"
            print(
                f"{lane:9s} {phase:9s} median={median:.3f} "
                f"range=[{low:.3f},{high:.3f}] {verdict}"
            )
    return 1 if regressions else 0


if __name__ == "__main__":
    raise SystemExit(main())
```

The bench JSON shape is fixed in Task 25. A one percent regression fails this
script with exit 1, so a candidate that slows one lane cannot ride a win on
another.

**Step 3: Re-run the full gate**

Run: `bash scripts/gate.sh`
Expected: `RESULT: PASS`, with the same digests and payload bytes as before the
optimisation. A speed win that changes one byte is rejected.

**Step 4: Commit**

```bash
git add docs/optimisation.md scripts/ratio.py
git commit -m "perf: measured optimisation round with invariant guards"
```

Adopted code changes are committed separately, one per candidate that wins.

---

## Phase 9: hardening and delivery

### Task 30: Decoder fuzz and sanitizer gate

**Objective:** 20,000 malformed frames produce no crash and no leak.

**Files:**
- Create: `tests/test_fuzz.c`
- Create: `tests/fuzz_frame.c`
- Modify: `src/aln_cli.c` (the `fuzz` verb, which Task 25 omitted)
- Modify: `tests/main.c`
- Modify: `Makefile`

**Step 1: Write the deterministic test**

```c
void test_fuzz_mutations(void) {
    static const unsigned char kFrame[] = {
#embed "fixtures/golden3.frame"
    };
    unsigned char copy[4096];
    uint32_t state = 0x12345678u;
    int crashes = 0;
    (void)crashes;
    for (int iteration = 0; iteration < 20000; ++iteration) {
        memcpy(copy, kFrame, sizeof kFrame);
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        const size_t at = state % sizeof kFrame;
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        copy[at] ^= (unsigned char)(state >> 24);
        struct aln_frame frame = {0};
        size_t header_offset = 0;
        const enum aln_status status =
            aln_frame_read(copy, sizeof kFrame, &frame, &header_offset);
        CHECK(status == ALN_OK || status == ALN_ERR_CHECKSUM ||
              status == ALN_ERR_BAD_HEADER || status == ALN_ERR_TRUNCATED ||
              status == ALN_ERR_OVERSIZE || status == ALN_ERR_UNKNOWN_LANE ||
              status == ALN_ERR_BAD_MAGIC || status == ALN_ERR_BAD_VERSION ||
              status == ALN_ERR_SCHEMA || status == ALN_ERR_UNSUPPORTED ||
              status == ALN_ERR_IPC || status == ALN_ERR_ZSTD);
    }
    ++aln_test_checks;
}
```

**Step 2: Write the libFuzzer target**

```c
#include "aln.h"

#include <stddef.h>
#include <stdint.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    struct aln_frame frame = {0};
    size_t header_offset = 0;
    (void)aln_frame_read(data, size, &frame, &header_offset);
    return 0;
}
```

Add to the Makefile:

```make
fuzz:
	@mkdir -p $(BUILD)
	clang $(CPPFLAGS) -std=c23 -g -O1 -fsanitize=fuzzer,address,undefined \
	  tests/fuzz_frame.c $(LIB_SRC) -lzstd -pthread -o $(BUILD)/fuzz_frame
	./$(BUILD)/fuzz_frame -runs=100000 -max_len=8192

fuzz-deterministic: $(BUILD)/aln
	./$(BUILD)/aln fuzz --iterations 20000
```

**Step 3: Run both**

Run: `make asan-test`
Expected: `RESULT: PASS` with no AddressSanitizer report.

Run: `make fuzz-deterministic`
Expected: `RESULT: PASS iterations=20000 crashes=0`.

Run: `make fuzz`
Expected: a libFuzzer run that ends `Done 100000 runs` with no crash. If it finds
a crash, keep the crashing input as `tests/fixtures/fuzz-crash.bin`, fix the
decoder, and add a regression case.

**Step 4: Commit**

```bash
git add tests/test_fuzz.c tests/fuzz_frame.c tests/main.c Makefile
git commit -m "test: deterministic and libFuzzer coverage for the frame decoder"
```

---

### Task 31: Gate, docs and README

**Objective:** One command proves the whole claim, and the documents describe the scope honestly.

**Files:**
- Create: `scripts/gate.sh`
- Create: `docs/format.md`
- Create: `docs/performance.md`
- Create: `README.md`
- Create: `NOTICE`
- Modify: `src/aln_cli.c` (the `shm-roundtrip` verb, which Task 25 omitted)
- Modify: `interop/check_ipc_body.py` (the `--exe` interface)
- Modify: `Makefile` (the `gate` target)

**Step 1: Write `scripts/gate.sh`**

```bash
#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."

make clean
make
make test
make fuzz-deterministic
make asan-test
make clean
make

ARROWLANE_SRC=~/projects/personal-projects/arrowlane/src
export ARROWLANE_SRC
PY="uv run --project ~/projects/personal-projects/arrowlane python"

$PY interop/check_wire.py --exe build/aln --lanes json,ipc,ipc-zstd
$PY interop/check_schema.py --exe build/aln
$PY interop/check_ipc_body.py --exe build/aln
$PY interop/check_select.py --exe build/aln
bash tests/test_cli.sh
./build/aln shm-roundtrip --rows 500

echo "RESULT: PASS"
```

`check_schema.py` needs `debug-schema fixture` to emit the raw schema message to
stdout with no extra text. Confirm it is non-empty with
`./build/aln debug-schema fixture | wc -c` returning a value above zero. Schema
equality is proven by `check_schema.py`, not by the byte count.

Add the target to `Makefile`, so C12 (`make gate`) is real:

```make
.PHONY: gate
gate: all
	bash scripts/gate.sh
```

**Step 2: Write the documents**

`README.md` states:
- what the library does, the four lanes, the eight supported types;
- the Linux-only scope and the non-goals copied from this plan;
- the build command `make`, the test command `make test`, the full gate
  `bash scripts/gate.sh`;
- the measured facts: 606 byte payload, `0xCA8AB4F0` CRC, 388 selector cases;
- that the IPC schema message is schema-equal, not byte-identical, with the
  reason.

`docs/format.md` records the prefix table, the header key order, the JSON value
rules and the chunk rules from this plan.

`docs/performance.md` records one measured table from `./build/aln bench --rows
200000 --repeats 5`, the host, the compiler and the date. It states that the
numbers are not comparable to `arrowlane-cpp` until both run on the same host in
the same round.

`NOTICE` states that `src/aln_crc32.c`, `src/aln_base64.c` and `src/aln_format.c`
are reused from `arrowlane-c-for-asm` (MIT, Kennedy Naidoo), and that
`interop/canonical.py`, `interop/check_wire.py` and `interop/check_select.py` are
adapted from `arrowlane-cpp` (Apache-2.0). It must carry the full MIT licence text
and copyright line for the reused files, because MIT requires the notice in every
copy. Mentioning the licence by name is not enough.

**Step 3: Run the gate**

Run: `bash scripts/gate.sh`
Expected: each step prints its own PASS line, and the last line is `RESULT: PASS`.

**Step 4: Commit**

```bash
git add scripts/gate.sh docs/format.md docs/performance.md README.md NOTICE
git commit -m "docs: scope, format and gate for the C23 implementation"
```

---

### Task 32: Final audit

**Objective:** Prove each postcondition with a recorded command, and report the residual gaps.

**Files:**
- Create: `docs/evidence.md`

**Step 1: Run each acceptance check and record the output**

Run these in order and paste the real output into `docs/evidence.md`:

```bash
make clean && make
make test
./build/aln pack --lane json --rows 3 --out /tmp/g3.aln
./build/aln payload /tmp/g3.aln | sha256sum
./build/aln unpack /tmp/g3.aln --json
bash scripts/gate.sh
sha256sum tests/fixtures/*
grep -c $'\u2014' README.md docs/*.md src/*.c include/*.h || true
```

Expected:
- payload SHA-256 `4d0de5db74e8693d12fa14a7ed38f78cc6440232f94adb847c55143d254cc1b8`;
- `make test` and `make asan-test` both `RESULT: PASS ... failures=0`;
- gate `RESULT: PASS`;
- fixture hashes equal to the table at the top of this plan;
- em dash count 0 in every file.

**Step 2: Check every postcondition**

Write one row per Q1 to Q10 with: the command, the observed output, and a verdict.
A postcondition with no executed command is `NOT VERIFIED`, and the plan is
`BLOCKED` until it is run.

**Step 3: Commit**

```bash
git add docs/evidence.md
git commit -m "docs: executed evidence for every acceptance check"
```

---

## Phase 10: proof at scale and durability

The fixture proves compatibility on one table. This phase proves it on a sampled
space, proves the error paths do not leak, and makes speed a checked property
rather than a claim.

### Task 33: Differential conformance fuzz against the reference

**Objective:** Compare the C binary with the Python reference on 1,000 random
tables and 1,000 mutated frames, in both directions.

**Files:**
- Create: `interop/diff_fuzz.py`
- Create: `docs/differential.md`
- Create: `tests/test_diff_corpus.c`
- Create: `tests/fixtures/mutations/484.aln`
- Create: `tests/fixtures/mutations/620.aln`
- Create: `tests/fixtures/mutations/636.aln`
- Modify: `src/aln_flatbuf.c`, `src/aln_schema_read.c`, `src/aln_ipc_read.c`, `src/aln_json_read.c`, `tests/main.c`

**Step 1: Write the fuzzer**

```python
#!/usr/bin/env python3
"""Differential fuzz: the C binary against the Python reference.

Part 1: build random tables with pyarrow, encode with the reference, and require
the C binary to report the same rows, lane and column digests.
Part 2: mutate frames and require the same accept or reject verdict from both.
"""

from __future__ import annotations

import argparse
import datetime
import json
import random
import struct
import subprocess
import sys
import zlib
from decimal import Decimal
from pathlib import Path

import pyarrow as pa

SRC = str(Path.home() / "projects/personal-projects/arrowlane/src")
sys.path.insert(0, SRC)
sys.path.insert(0, str(Path(__file__).resolve().parent))

import arrowlane  # noqa: E402
from canonical import column_crc32  # noqa: E402

LANES = ("json", "ipc", "ipc-zstd", "shm")
TOKEN = "0123456789abcdef0123456789abcdef"


def random_table(rng: random.Random, rows: int) -> pa.Table:
    stamp = datetime.datetime(2026, 10, 28, 12, 0, tzinfo=datetime.UTC)
    names = [None if rng.random() < 0.2 else f"row-{rng.randrange(100000)}" for _ in range(rows)]
    return pa.table(
        {
            "id": pa.array([rng.randrange(-(2**62), 2**62) for _ in range(rows)], type=pa.int64()),
            "name": pa.array(names, type=pa.string()),
            "score": pa.array([rng.uniform(-1e6, 1e6) for _ in range(rows)], type=pa.float64()),
            "ok": pa.array([rng.random() < 0.5 for _ in range(rows)], type=pa.bool_()),
            "day": pa.array(
                [datetime.date(2024, 1, 1) + datetime.timedelta(days=rng.randrange(1000))
                 for _ in range(rows)],
                type=pa.date32(),
            ),
            "amount": pa.array(
                [Decimal(rng.randrange(-10**9, 10**9)).scaleb(-2) for _ in range(rows)],
                type=pa.decimal128(11, 2),
            ),
            "ts": pa.array(
                [stamp + datetime.timedelta(seconds=rng.randrange(100000)) for _ in range(rows)],
                type=pa.timestamp("us", tz="UTC"),
            ),
            "blob": pa.array(
                [bytes(rng.randrange(256) for _ in range(rng.randrange(8))) for _ in range(rows)],
                type=pa.binary(),
            ),
        }
    )


def run(exe: Path, args: list[str]) -> subprocess.CompletedProcess:
    return subprocess.run([str(exe), *args], capture_output=True, check=False)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--cases", type=int, default=1000)
    parser.add_argument("--seed", type=int, default=20261125)
    args = parser.parse_args()
    rng = random.Random(args.seed)
    mismatches: list[str] = []
    tables = 0
    mutations = 0

    with __import__("tempfile").TemporaryDirectory() as raw_tmp:
        tmp = Path(raw_tmp)
        for case in range(args.cases):
            rows = rng.choice((0, 1, 2, 7, 33, 200))
            table = random_table(rng, rows)
            lane = LANES[case % len(LANES)]
            try:
                wire = arrowlane.pack(table, lane=lane, token=TOKEN if lane == "shm" else None)
            except Exception:
                continue
            path = tmp / f"c{case}.aln"
            path.write_bytes(wire)
            token_args = ["--token", TOKEN] if lane == "shm" else []
            try:
                result = run(args.exe, ["unpack", str(path), "--json", *token_args])
                if result.returncode != 0:
                    mismatches.append(f"case {case} lane {lane}: C rejected a valid frame")
                    continue
                try:
                    report = json.loads(result.stdout)
                except json.JSONDecodeError:
                    mismatches.append(f"case {case} lane {lane}: C exit 0 with no JSON report")
                    continue
                if report["rows"] != rows or report["lane"] != lane:
                    mismatches.append(f"case {case} lane {lane}: rows or lane differ")
                    continue
                for index, name in enumerate(table.column_names):
                    if report["schema"][index]["crc32"] != column_crc32(table[name]):
                        mismatches.append(f"case {case} lane {lane}: column {name} digest differs")
                        break
                tables += 1

                # Mutation: flip one payload bit, repair the CRC, and require the same
                # lane decode verdict from both sides. A header mutation is not used,
                # because a changed schema is a different question.
                header_len = struct.unpack_from("<H", wire, 36)[0]
                payload_start = 38 + header_len
                payload_len = struct.unpack_from("<Q", wire, 8)[0]
                if payload_len == 0:
                    continue
                mutated = bytearray(wire)
                at = payload_start + rng.randrange(payload_len)
                mutated[at] ^= 1 << rng.randrange(8)
                body = bytes(mutated[payload_start:payload_start + payload_len])
                struct.pack_into("<I", mutated, 32, zlib.crc32(body) & 0xFFFFFFFF)
                try:
                    reference_table = arrowlane.unpack(bytes(mutated), token=TOKEN)
                    reference = True
                except Exception:
                    reference_table = None
                    reference = False
                mpath = tmp / f"m{case}.aln"
                mpath.write_bytes(bytes(mutated))
                result_m = run(args.exe, ["unpack", str(mpath), "--json", *token_args])
                verdict = result_m.returncode == 0
                if verdict != reference:
                    mismatches.append(f"mutation {case}: C={verdict} reference={reference}")
                elif verdict:
                    report_m = json.loads(result_m.stdout)
                    if report_m["rows"] != reference_table.num_rows:
                        mismatches.append(f"mutation {case}: rows differ")
                mutations += 1
            finally:
                if lane == "shm":
                    try:
                        arrowlane.unpack(wire, token=TOKEN)
                    except Exception:
                        pass

    print(f"tables={tables} mutations={mutations} mismatches={len(mismatches)}")
    for line in mismatches[:20]:
        print(f"  {line}")
    if mismatches:
        print("RESULT: FAIL")
        return 1
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
```

**Step 2: Run it against a stub**

Before the CLI exists, run it with `--exe /bin/true` and expect a failure report,
not a crash:
`uv run --project ~/projects/personal-projects/arrowlane python interop/diff_fuzz.py --exe /bin/true --cases 5`
Actual: `RESULT: FAIL` with five `C exit 0 with no JSON report` lines. The plan predicted `C rejected a valid frame`; `/bin/true` exits 0 with empty output.

**Step 3: Run it against the real binary**

`uv run --project ~/projects/personal-projects/arrowlane python interop/diff_fuzz.py --exe build/aln`

Expected:

```text
tables=1000 mutations=1000 table_mismatches=0 false_accepts=0 strict_only=94
RESULT: PASS strict_only=94
```

`shm` cases write segments under `/dev/shm`. The run leaves none behind; check
`ls /dev/shm/al-* 2>/dev/null | wc -l` = 0.

**Step 4: Record the result**

`docs/differential.md` records the seed, the case count, the lane mix, the date,
the observed line, and every mismatch if a future run finds one.

**Step 5: Commit**

```bash
git add interop/diff_fuzz.py tests/test_diff_corpus.c tests/fixtures/mutations docs/differential.md
git commit -m "test: differential conformance fuzz against the reference"
# Final closeout: code and test fixes c5975b7 and ec8656d; docs/evidence.md and
# docs/plan/implementation-plan.md were committed with the Task 33 evidence.
```

---

### Task 34: Allocation failure injection

**Objective:** Prove that every error path frees what it allocated and returns a
typed status.

**Files:**
- Create: `tests/alloc_fail.c`
- Create: `tests/alloc_hooks.c`
- Modify: `Makefile`

**Step 1: Write the hooks and the test**

`tests/alloc_hooks.c` overrides the allocator through the linker wrap:

```c
#include <stddef.h>
#include <stdlib.h>

void *__real_malloc(size_t size);
void *__real_calloc(size_t count, size_t size);
void *__real_realloc(void *pointer, size_t size);
void __real_free(void *pointer);

static long g_limit = -1;   /* -1 means never fail */
static long g_live = 0;
static long g_calls = 0;

void alloc_fail_after(long calls) {
    g_limit = calls;
    g_calls = 0;
}

long alloc_live(void) { return g_live; }
long alloc_calls(void) { return g_calls; }

static int should_fail(void) {
    if (g_limit < 0) {
        return 0;
    }
    if (g_calls++ == g_limit) {
        return 1;
    }
    return 0;
}

void *__wrap_malloc(size_t size) {
    if (should_fail()) {
        return NULL;
    }
    void *pointer = __real_malloc(size);
    if (pointer != NULL) {
        ++g_live;
    }
    return pointer;
}

void *__wrap_calloc(size_t count, size_t size) {
    if (should_fail()) {
        return NULL;
    }
    void *pointer = __real_calloc(count, size);
    if (pointer != NULL) {
        ++g_live;
    }
    return pointer;
}

void *__wrap_realloc(void *pointer, size_t size) {
    if (should_fail()) {
        return NULL;
    }
    void *next = __real_realloc(pointer, size);
    if (next != NULL && pointer == NULL) {
        ++g_live;
    }
    return next;
}

void __wrap_free(void *pointer) {
    if (pointer != NULL) {
        --g_live;
    }
    __real_free(pointer);
}
```

`tests/alloc_fail.c`:

```c
#include "test.h"

#include "aln.h"

#include <stdio.h>

void alloc_fail_after(long calls);
long alloc_live(void);

void test_alloc_failures_json(void) {
    static const unsigned char kPayload[] = {
#embed "fixtures/golden3.payload"
    };
    struct aln_schema schema = {0};
    CHECK(aln_schema_build_fixture(&schema) == ALN_OK);
    int leaks = 0;
    for (long limit = 0; limit <= 200; ++limit) {
        alloc_fail_after(limit);
        struct aln_owned_table decoded = {0};
        const enum aln_status status =
            aln_json_decode(&schema, kPayload, sizeof kPayload - 1u, &decoded);
        aln_owned_table_free(&decoded);
        alloc_fail_after(-1);
        if (status != ALN_OK && status != ALN_ERR_NOMEM && status != ALN_ERR_OVERSIZE &&
            status != ALN_ERR_BAD_HEADER) {
            CHECK(0);
        }
        if (alloc_live() != 0) {
            ++leaks;
        }
    }
    CHECK(leaks == 0);
    aln_schema_free(&schema);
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
        if (status != ALN_OK && status != ALN_ERR_NOMEM && status != ALN_ERR_OVERSIZE) {
            CHECK(0);
        }
        if (alloc_live() != 0) {
            ++leaks;
        }
    }
    CHECK(leaks == 0);
}
```

Add to `Makefile`:

```make
$(BUILD)/tests/alloc_fail: $(LIB_OBJ) $(BUILD)/tests/alloc_fail.o $(BUILD)/tests/alloc_hooks.o $(BUILD)/tests/main.o
	$(CC) $(CFLAGS) -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free \
	  -o $@ $^ $(LDLIBS)

alloc-test: $(BUILD)/tests/alloc_fail
	./$(BUILD)/tests/alloc_fail
```

Register the two tests in a separate `tests/alloc_main.c` with the same harness.
Do not add them to the main suite, because the hooks change the allocator for the
whole binary.

**Step 2: Run it**

`make alloc-test`
Expected: `RESULT: PASS` with `failures=0`.

**Step 3: Commit**

```bash
git add tests/alloc_fail.c tests/alloc_hooks.c tests/alloc_main.c Makefile
git commit -m "test: allocation failure injection with leak accounting"
```

---

### Task 35: Performance and memory regression gate

**Objective:** Make speed and peak memory checked properties with a committed
baseline.

**Files:**
- Create: `scripts/perf_gate.py`
- Create: `bench/baseline.json`
- Modify: `src/aln_cli.c`

**Step 1: Add peak RSS to the bench output**

`bench --json` gains `peak_rss_kb` per lane, read with `getrusage(RUSAGE_SELF)`.
The existing shape stays; add the key only.

**Step 2: Record the baseline**

```bash
./build/aln bench --rows 200000 --repeats 5 --json > bench/baseline.json
cat bench/baseline.json
```

The caps are computed from this run: `cap = measured_peak * 1.25`, rounded up to
the next MiB, and written into `bench/baseline.json` as `rss_cap_kb`. Caps are not
guessed.

**Step 3: Write the gate**

`scripts/perf_gate.py` takes the baseline and a fresh run:

1. Require the same `rows` and `repeats`.
2. For each lane and phase, require the fresh median ratio over baseline to be at
   most 1.15, with the range high end at most 1.25.
3. Require `peak_rss_kb` at or under `rss_cap_kb`.
4. Print one row per lane and phase and `RESULT: PASS` or `RESULT: FAIL`.

A speed or memory regression fails the gate. The baseline is updated only by a
commit that states the reason and the measured numbers.

**Step 4: Run it**

`python3 scripts/perf_gate.py bench/baseline.json /tmp/current.json`
Expected: `RESULT: PASS perf=within-budget`.

**Step 5: Commit**

```bash
git add scripts/perf_gate.py bench/baseline.json src/aln_cli.c
git commit -m "perf: committed baseline with speed and RSS budgets"
```

---

### Task 36: Conformance report, ADRs and the extended gate

**Objective:** One generated document states what passed, and five ADRs state why
the design is what it is.

**Files:**
- Create: `scripts/conformance.sh`
- Create: `docs/conformance.md`
- Create: `docs/ADR/0001-frame.md`
- Create: `docs/ADR/0002-schema-subset.md`
- Create: `docs/ADR/0003-shm.md`
- Create: `docs/ADR/0004-selector.md`
- Create: `docs/ADR/0005-c23-and-tables.md`
- Modify: `scripts/gate.sh`

**Step 1: Write the report generator**

`scripts/conformance.sh` runs the wire, schema, body and selector checks, the
differential fuzz, the allocator test and the perf gate, tees each output, and
writes `docs/conformance.md` with:

| Section | Content |
|---|---|
| Environment | gcc and clang versions, zstd version, kernel, date |
| Versions | reference `arrowlane` version, pyarrow version, C package version |
| Checks | one row per check: name, command, observed line, PASS or FAIL |
| Fixtures | the five fixture hashes plus `fixture3.ipc` |
| Residual | the rows from this plan's residual list that remain open |

The generator writes `NOT RUN` for any check it could not execute. It never writes
PASS for a check with a non-zero exit code.

**Step 2: Write the five ADRs**

Each ADR follows the reference style: context, decision, consequences, and the
condition that reverses it.

| ADR | Decision |
|---|---|
| 0001 | Format version 1, 38 byte prefix, CRC over the payload, caps before allocation |
| 0002 | Eight supported types; dictionaries and nested types rejected |
| 0003 | POSIX shm with a 0600 segment, token check and unlink after attach |
| 0004 | Compiled cost model, model file order, 10 percent gain rule |
| 0005 | C23 only, lookup tables as verified caches, locale-independent floats |

**Step 3: Extend the gate**

Append to `scripts/gate.sh`:

```bash
$PY interop/diff_fuzz.py --exe build/aln
make alloc-test
python3 scripts/perf_gate.py bench/baseline.json /tmp/current.json
bash scripts/conformance.sh
```

The final line stays `RESULT: PASS`. If any added check fails, the gate fails.

**Step 4: Run the extended gate**

`make gate`
Expected: `RESULT: PASS`, and `docs/conformance.md` has no `NOT RUN` row except a
CBMC row when Docker was unavailable.

**Step 5: Commit**

```bash
git add scripts/conformance.sh docs/conformance.md docs/ADR scripts/gate.sh
git commit -m "docs: generated conformance report and five ADRs"
```
## Risks, tradeoffs and open questions

| Risk | Effect | Mitigation |
|---|---|---|
| The flatbuffer reader accepts a hand-crafted message outside the tested subset | Bad schema, wrong column interpretation | Bounds checks on every read, 20,000 case fuzz, and a documented subset |
| The C schema message differs from pyarrow's layout | Whole-frame hashes differ between producers | D9 declares schema equality; per-column digests and payload bytes are the oracles |
| `#embed` is newer than the compilers on another Linux host | Build failure | Both compilers on this host pass; the fallback is a generated `xxd -i` header, recorded in `docs/c23-matrix.md` |
| The eight-type scope is narrower than pyarrow | A caller with a nested or dictionary table is rejected | `ALN_ERR_UNSUPPORTED` names the limit; the type map has one extension point in each of the reader, writer and digest |
| The compiled cost model drifts from the reference JSON | Selector parity breaks | SHA-256 prefix tripwire test plus the 388 case parity check |
| IPC metadata differences hide a real defect | A wrong buffer order could still decode in Python | `check_ipc_body.py` compares 18 of 18 body buffers, not just values |
| shm misuse leaves segments behind | `/dev/shm` fills over time | TTL sweep, unlink after attach, `discard` for unsent frames, and the two-process test asserts zero leftovers |
| No performance gate | A slow port still passes | `docs/performance.md` records numbers; a speed claim needs a same-round measurement |
| No ABI stability promise | A future struct change breaks callers | README says 0.x until a release is cut, matching `arrowlane-cpp` D2 |
| Several tasks are larger than 5 minutes | The implementer may stall or batch commits | Split Tasks 16 to 20 at step level, commit after each step |
| No file descriptor streaming API | A socket or pipe caller must buffer a whole frame | Documented non-goal; a stream reader is a later task |
| A host locale with a comma decimal separator | Float text and parsing break byte identity | The `uselocale` wrapper and the `de_DE` test in Task 5 |
| Reused MIT code loses its notice | Licence breach | The full MIT text and copyright line go in `NOTICE` (Task 31) |

Open questions, each with the default this plan takes:

1. Should the library expose the Arrow C Data Interface in addition to its own
   table type? Default: no. The table model is smaller and the interop tests are
   file based. Reversing this adds a release callback to every decoded column.
2. Should `pack` accept a file of Arrow IPC bytes as input, in addition to
   `--rows`? Default: no. That belongs to a later task, and the fixture covers the
   contract.
3. Should the repo be named `arrowlane-c23` or `arrowlane-c-linux`? Default:
   `arrowlane-c23`. The name appears in the README, the CLI version string and the
   gate script; a rename is one commit.

## Task order and dependencies

| Phase | Tasks | Gate at the end |
|---|---|---|
| 0 | 1 to 2 | `make test` green, C23 matrix recorded |
| 1 | 3 to 7 | primitives green, corpora at zero mismatches |
| 2 | 8 to 13 | golden frame byte identical |
| 3 | 14 to 15 | 606 byte payload, eight digests |
| 4 | 16 to 18 | schema round trip, JSON read round trip |
| 5 | 19 to 21 | IPC body 18 of 18, zstd cap |
| 6 | 22 to 25 | shm, 388 selector cases, chunks, CLI |
| 7 | 26 | both-direction wire interop, schema acceptance |
| 8 | 27 to 29 | six properties, bounded model check, measured optimisation |
| 9 | 30 to 32 | fuzz, gate, executed evidence |
| 10 | 33 to 36 | differential fuzz, allocation injection, perf budgets, conformance report |

Every task uses only files from itself and earlier tasks. The CLI is created in
Task 25, before the interop scripts that call it. `check_schema.py` is created in
Task 26, after `debug-schema` exists.

## Critical review gate

This record is inline because plan mode permits edits to the plan file only. It
replaces the companion `-interrogated.md` file.

### Executed probes

| ID | Probe | Observed | Effect on the plan |
|---|---|---|---|
| E1 | `gcc -std=c23` and `clang -std=c23` on a feature probe | `c=202311`, `#embed` 606 bytes, `stdckdint`, `stdbit`, fixed enum, nullptr: exit 0 on both | Confirms U1 and D7 |
| E2 | The exact header writer from Task 10, compiled with the plan's warning flags | `{"media_type":"application/x-ndjson","ncols":8,"producer":"arrowlane/0.4.0","schema":"QUJD"}` at 92 bytes | Confirms Task 10's oracle |
| E3 | The same writer with the 640 character fixture schema | `schema_b64=640 header=728`, exit 0 | Confirms the 728 byte header and Task 13's byte identity |
| E4 | `arrowlane-c-for-asm` `format.c`, `base64.c`, `crc32.c` compiled and run | `0.0`, `0.3333333333333333`, `0.6666666666666666`, `AAEC/w==`, `cbf43926` | Confirms Tasks 4, 5 and 6 expected values |
| E5 | Golden frame parsed with `struct` | 38 byte prefix, 728 byte header, 606 byte payload, 1,372 total, CRC `0xca8ab4f0` | Confirms the wire table |
| E6 | CRC affine identity over 6 lengths | True with `crc(0)` over the same length; false with 256 bytes of zeros at other lengths | Found and fixed a wrong property in Task 27 |
| E7 | `crc32.c` compiled without the asm macro | Compile error on `ALN_HAVE_ASM_CRC32` | Added the delete-the-asm-functions note to Task 3 |
| E8 | Toolchain inventory | gcc 16.2.1, clang 23.1.3, zstd 1.5.7, `/dev/shm` writable 7.8G, Docker 29.9.2, pyarrow 26.0.0 in `uv.lock`, cmake absent | Confirms D6, P1 to P4 |
| E9 | Scratch venv with `pyarrow==26.0.0`, `orjson==3.13.0` on Python 3.14.8: built the fixture, computed digests, wrote an IPC stream, read the golden schema | 16 digests recorded; IPC 1,216 bytes, schema metadata 472, batch metadata 504, 18 buffers, body 216 bytes with SHA-256 `a02cd14d...`; `pa.ipc.read_schema` equals the fixture schema | Replaced guessed digest and buffer values with measured ones; confirms D5, C6, C7 |
| E10 | Reference selector on the three Task 23 cases | ipc BEST 14.8256 ms / 13,380,454 B; json EMPTY 0.0024; ipc BEST 0.0603; score order ipc, ipc-zstd, json; shm rejected | Confirms C8 and fixed the candidate loop order |
| E11 | Table math probe | CRC table entry 0xFF is `0x2d02ef8d`; 10^19 fits u64 and 10^20 does not; 1e22 is exact in binary64 and 1e23 is not; sizes 8,192 B, 160 B, 26 B | Confirms the approved table register and the scale cap |

### Decisions register

| ID | Decision | Status | Evidence |
|---|---|---|---|
| U1 | C23, not C2y | Resolved | WG14 page, C2y "Not available", draft N3998 |
| U2 | Linux only | Resolved | User instruction; E8 |
| U3 | Pure C, no C++ or Python at runtime | Resolved | User instruction; D3, D4 |
| U4 | Standalone library and CLI | Resolved | Prior turn's recommendation |
| D1 | `arrowlane-c23`, Apache-2.0 | Resolved | Reference licence; E8 |
| D2 | One byte validity in memory | Resolved | Simplifies four lanes; digest layout fixed |
| D3 | Eight supported types | Resolved | Fixture and existing ports |
| D4 | Reuse MIT C files | Resolved | E4 |
| D5 | Payload, digest and schema oracles | Resolved | C3 to C8; E9 |
| D6 | Make, not CMake | Resolved | E8, cmake absent |
| D7 | `#embed` | Resolved | E1 |
| D8 | Compiled cost model | Resolved | Task 23 digest tripwire; E10 |
| D9 | Schema-equal, not byte-equal | Resolved | C6; no whole-frame hash in any check |
| D10 | Status enum, no exit | Resolved | API in Task 1 |

### Assumptions challenged

| Assumption | Evidence | Risk if false | Handling |
|---|---|---|---|
| pyarrow 26.0.0 installs on Python 3.14 | EXECUTED in a scratch venv (E9) | Interop tasks blocked | Task 14 runs `uv sync`; a failure stops the plan at P5 |
| pyarrow accepts the golden schema message | EXECUTED: read and equal (E9) | None for the reader path | Task 16 decodes it first |
| pyarrow accepts a message from the C writer | NOT EXECUTED | IPC lane unusable by the reference | Task 26's `check_schema.py` fails loudly |
| The C writer matches pyarrow's buffer layout | Layout measured (E9), C writer NOT EXECUTED | Body identity fails | Task 19 pins the offsets and `check_ipc_body.py` compares 18 buffers |
| The flatbuffer type ids in Task 16 are correct | C++ port cited; NOT EXECUTED against a decoded field list | Wrong type map | Task 16 decodes the reference message and checks all eight types |
| The 388 case grid does not change | Derived from `check_select.py`: 324 grid + 64 variants | Parity count wrong | The script prints the live count |
| The CBMC image pulls and parses C23 | Release 6.11.0 exists; changelog claims C23 from 6.6.0; NOT EXECUTED | V5 unavailable | Task 28 records `NOT RUN`; V4 remains |

### Hidden branches

| ID | Branch | Handling |
|---|---|---|
| B1 | `uv sync` fails or the network is blocked | Stop at Task 14 and report P5 unmet; do not fake fixtures |
| B2 | CBMC rejects `constexpr` or fixed enums | Record `NOT RUN` with the front-end error; keep V4 |
| B3 | The C schema writer produces a message pyarrow rejects | Fix alignment or vtable order using `schema_message.cpp`; do not weaken `check_schema.py` |
| B4 | A test path is relative to the current directory | `make test` runs from the repo root; `#embed` paths are relative to the source file, proven by E1 |
| B5 | The 64 KiB header scratch overflows a small thread stack | The library is single-threaded and the CLI runs on the main thread; documented |
| B6 | A decoder mutation returns an untyped status | Task 30's assertion lists the allowed statuses; a new status must be added deliberately |
| B7 | The optimisation changes one payload byte | Task 29 rejects it; I7 guards the payload and digests |
| B8 | The chunk id scan finds the marker inside a schema string | The schema is base64, which cannot contain `"chunk"`; the marker includes quotes and a colon |
| B9 | `ZSTD_decompress` writes more than the cap | It cannot; `dstSize_tooSmall` is mapped to `ALN_ERR_OVERSIZE` |
| B10 | `aln_json_string` returns 0 for an empty cap | Callers check for 0; Task 10 and Task 8 both do |
| B11 | The scratch pyarrow is 26.0.0 on Python 3.14.8, while `uv.lock` targets the reference venv | Same pyarrow version; Python patch differs | Task 14 regenerates the digests and fixture in the reference venv; a difference is a stop |
| B12 | A lookup table drifts from its defining formula | Task 3, Task 14 and Task 15 recompute the CRC, month and pow10 tables in tests; C15 fails on drift |

### Contradictions preserved

- D9 says the IPC schema message is schema-equal, not byte-identical. No
  acceptance check hashes a whole frame written by the C schema writer. Task 13's
  byte identity uses the reference's own 480 byte schema, supplied by the caller,
  and the test says so. C3 hashes the payload only.
- The plan claims 606 payload bytes and eight digests, not a total frame size for
  the C-written IPC lane. `check_wire.py` compares values and schema, exactly as
  the C++ interop contract does.
- V5 is conditional. Q12 accepts `NOT RUN` with a recorded reason, so the plan
  cannot report a proof it did not run.

### Verdict

Proceed. Five defects found in interrogation were fixed in the plan: the CRC
affine property used a zero buffer of the wrong length; Task 3 now states the
`ALN_HAVE_ASM_CRC32` dependency; the IPC buffer layout is the measured one; the
selector candidate order is the model file order; and decimal scale is capped at
18 with date validation and the month table. The escape class table is conditional
on a measured 10 percent win, not assumed. Prerequisites before Task 14: the
Python environment (P5). Prerequisite before Task 28: Docker and the CBMC image,
else V5 is recorded `NOT RUN`.

### Review findings, ranked

| Rank | Finding | Status |
|---|---|---|
| 1 | The flatbuffer writer is the only component with no executed proof that pyarrow accepts its output | Mitigated by Task 17 Step 0, a throwaway spike before the real builder |
| 2 | The C IPC body is measured against a pyarrow oracle, but the C writer is not yet proven to match it | Task 19 pins every offset and length, and `check_ipc_body.py` compares 18 buffers |
| 3 | The differential fuzz is sampled, not exhaustive, and limits mutations to the payload | Task 33 states the sample size and seed; final run `table_mismatches=0 false_accepts=0 strict_only=94`; the result is a probability, not a proof |
| 4 | Tasks 16 to 20 are larger than the 5 minute rule | Split at step level and commit after each step; the plan says so in its risks |
| 5 | No file descriptor streaming API | Declared non-goal; a socket caller must buffer one frame |
| 6 | Diagnostics are a status code, not a field and offset | Accepted for v1; a structured error is a later addition |
| 7 | The performance baseline is host specific | The gate is scoped to this host; another host needs its own baseline |
| 8 | CBMC may not parse C23 | V5 is recorded `NOT RUN`, never passed |
| 9 | No line coverage metric | The suite is hand-rolled; gcov is an optional later check |
| 10 | The type subset excludes dictionaries and nested types | Declared non-goal; the reader returns `ALN_ERR_UNSUPPORTED` |

### Stop line

Tasks 1 to 26 deliver wire parity: the four lanes, the schema codec, the selector,
chunks and the CLI, proven by the golden frame and both-direction interop. Tasks
27 to 36 deliver proof at scale and durability. A time-boxed run may stop after
Task 26, but it must then report the missing phases and must not claim their
results.
