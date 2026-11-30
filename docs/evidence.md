# Executed evidence

| Item | Value |
|---|---|
| Host | Linux 7.2.15-4-omarchy x86_64 |
| CPU | AMD Ryzen 7 5800X3D 8-Core Processor |
| Compiler | gcc (GCC) 16.2.1 20260810 |
| Date | 2026-11-27 |
| Base commit | `053dbab`; Task 33 closeout `c5975b7` and `ec8656d` |
| Audit change | `tests/test_shm.c` asserts the shm file mode is 0600; Task 33 adds the 484/620/636 differential regressions and the Q13 record |

## Commands and output

### Build and unit tests

```text
$ make clean && make
built build/aln
$ make test
ok 49 - zstd round trip
ok 52 - shm round trip
ok 53 - shm rejects
ok 60 - property crc affine
ok 61 - property base64 inverse
ok 62 - property float round trip
ok 63 - property escape inverse
ok 64 - property table round trip
ok 65 - property selector
ok 66 - fuzz mutations
ok 67 - differential reject 484
ok 68 - differential reject 620
ok 69 - differential reject 636
RESULT: PASS checks=40177 failures=0
```

### Golden payload

```text
$ ./build/aln pack --lane json --rows 3 --out /tmp/g3.aln
pack_rc=0
$ ./build/aln payload /tmp/g3.aln | sha256sum
4d0de5db74e8693d12fa14a7ed38f78cc6440232f94adb847c55143d254cc1b8  -
$ ./build/aln payload /tmp/g3.aln | wc -c
606
$ ./build/aln unpack /tmp/g3.aln --json
{"lane":"json","rows":3,"columns":8,"schema":[{"name":"id","crc32":1230776174},{"name":"name","crc32":986060978},{"name":"score","crc32":168689230},{"name":"ok","crc32":2438872324},{"name":"day","crc32":402418219},{"name":"amount","crc32":194842025},{"name":"ts","crc32":2137657339},{"name":"blob","crc32":454640162}]}
```

### Gate

`$ make gate` exited 0. Key lines, in order:

```text
RESULT: PASS checks=40177 failures=0
RESULT: PASS iterations=20000 crashes=0
RESULT: PASS checks=40177 failures=0
OK: 500 rows, 3 lanes, both directions, values and schema identical
OK: 8 fields, schema equal
18 of 18 buffers identical
table equal True
OK: 388 cases, lane, reason, ms, bytes, scores and rejected identical
RESULT: PASS cli
RESULT: PASS shm rows=500
formal: NOT RUN (CBMC 6.11.0 cannot parse C23 static constexpr)
RESULT: PASS formal=not-run
```

The first `checks=40177` is `make test`. The second is `make asan-test`. The
`iterations=20000` line is `make fuzz-deterministic`.

## Postconditions Q1 to Q10

| ID | Command | Observed | Verdict |
|---|---|---|---|
| Q1 | `make test` | `RESULT: PASS checks=40177 failures=0` | VERIFIED |
| Q2 | `pack --lane json --rows 3`; `payload \| sha256sum` | 606 bytes, `4d0de5db74e8693d12fa14a7ed38f78cc6440232f94adb847c55143d254cc1b8` | VERIFIED |
| Q3 | `check_wire.py --exe build/aln --lanes json,ipc,ipc-zstd` | `OK: 500 rows, 3 lanes, both directions, values and schema identical` | VERIFIED |
| Q4 | `check_wire.py`; `unpack /tmp/g3.aln --json` | both directions identical; `rows=3`, `columns=8`, eight schema digests | VERIFIED |
| Q5 | `check_ipc_body.py --exe build/aln` | `18 of 18 buffers identical`; `table equal True` | VERIFIED |
| Q6 | `check_select.py --exe build/aln` | `OK: 388 cases, lane, reason, ms, bytes, scores and rejected identical` | VERIFIED |
| Q7 | `make test`, case `ok 49 - zstd round trip` | cap one byte short returns `ALN_ERR_OVERSIZE`; `too_small.data == nullptr` | VERIFIED |
| Q8 | `make test`, cases `ok 52` and `ok 53` | mode 0600, unlinked after attach, wrong token `ALN_ERR_AUTH`, CRC mismatch `ALN_ERR_CHECKSUM` | VERIFIED |
| Q9 | `make asan-test`; `make fuzz-deterministic` | `RESULT: PASS checks=40177 failures=0`; `RESULT: PASS iterations=20000 crashes=0` | VERIFIED |
| Q10 | `make gate` | exit 0; every step PASS; final `RESULT: PASS formal=not-run` | VERIFIED |

Q8's mode check is the audit change. It uses `stat` before the read and
`(st_mode & 0777) == 0600`. Q10's final line carries `formal=not-run` because
Task 28 requires the formal state in the last line. CBMC still cannot parse C23
`static constexpr`, so the plain `RESULT: PASS` in the plan is satisfied with
that suffix.

## Residual postconditions

| ID | State | Reason |
|---|---|---|
| Q11 | VERIFIED | `ok 60` to `ok 65`, `RESULT: PASS checks=40177 failures=0` |
| Q12 | NOT RUN | `include/aln.h:11: syntax error before 'constexpr'`; `PARSING ERROR`; see `docs/formal.md` |
| Q13 | VERIFIED | differential fuzz ran: `tables=1000 mutations=1000 table_mismatches=0 false_accepts=0 strict_only=94`; see `docs/differential.md` |
| Q14 | VERIFIED | `make alloc-test` prints `RESULT: PASS checks=9 failures=0` |
| Q15 | VERIFIED | `python3 scripts/perf_gate.py bench/baseline.json build/bench-current.json` prints `RESULT: PASS perf=within-budget` |
| Q16 | VERIFIED | `bash scripts/conformance.sh` prints `RESULT: PASS checks=16 failures=0`; `docs/conformance.md` has 16 PASS rows and one NOT RUN row |

## Fixture hashes

Observed with `sha256sum tests/fixtures/*`:

| File | Bytes | SHA-256 | Plan value | Match |
|---|---:|---|---|---|
| `golden3.payload` | 606 | `4d0de5db74e8693d12fa14a7ed38f78cc6440232f94adb847c55143d254cc1b8` | same | yes |
| `golden3.frame` | 1,372 | `978581e0043783e7433fd500f22d02a68ac434be77f8a30f7bed5d0fcf08f1a7` | same | yes |
| `golden3.schema` | 640 | `0024b8cd13d321ddb22799756400195e37846fbfdeb04234cd4bdf805ed67759` | same | yes |
| `float_corpus.txt` | 177,180 | `20c69a7fed0dc069ec85f095723b8dfe6a3ac201fda137e95b0f8d5398af9de2` | same | yes |
| `string_corpus.txt` | 1,821 | `f18fd5c8b65f96dc28db345a03feb4763afa9d7505bf230bfa71da8c25e1225d` | same | yes |
| `golden3.ipc` | 1,216 | `71ac4f8efc850adea379b7e370854e35c038275562a0f6a7a439233d8fe3e520` | same stream hash | yes |
| `fixture3.ipc` | 1,216 | `71ac4f8efc850adea379b7e370854e35c038275562a0f6a7a439233d8fe3e520` | same stream hash | yes |
| `digests_3.txt` | | `e56672e6df134de733acadcc48f913bbba34432f1afae65ae240376c101b4030` | generated | n/a |
| `digests_500.txt` | | `ad5737429db00f445415e43d24790e38fe3b330b5872b55fb7b4490978e43681` | generated | n/a |

## Em dash check

`grep -c $'\u2014' README.md docs/*.md src/*.c include/*.h` returned 0 for every
listed file. This includes `README.md`, `docs/c23-matrix.md`, `docs/formal.md`,
`docs/format.md`, `docs/optimisation.md`, `docs/performance.md`, every `src/*.c`
file and `include/aln.h`.

## Phase 10 closeout

| Check | Command | Observed |
|---|---|---|
| Allocation failures | `make alloc-test` | `RESULT: PASS checks=9 failures=0` |
| Perf gate pass | `python3 scripts/perf_gate.py bench/baseline.json build/bench-current.json` | `RESULT: PASS perf=within-budget` |
| Perf gate fail | `python3 scripts/perf_gate.py bench/baseline.json build/bench-slow.json` | `RESULT: FAIL perf=budget-exceeded`, exit 1 |
| Conformance | `bash scripts/conformance.sh` | `RESULT: PASS checks=16 failures=0` |
| Full gate | `make gate` | `RESULT: PASS formal=not-run` |

Q12 remains `NOT RUN`. CBMC 6.11.0 cannot parse C23 `static constexpr`.
