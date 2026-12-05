# Differential conformance fuzz

| Item | Value |
|---|---|
| Date | 2026-11-27 |
| Host | Linux 7.2.15-4-omarchy x86_64, AMD Ryzen 7 5800X3D |
| Seed | 20261125 |
| Cases | 1,000 tables and 1,000 mutations |
| Lanes | json, ipc, ipc-zstd |
| Rows per table | 1, 2, 7, 33, 200 |
| Reference | arrowlane 0.4.0, pyarrow 26.0.0 |
| C binary | build/aln at ec8656d |

## Command

```text
ARROWLANE_SRC=~/projects/personal-projects/arrowlane/src \
uv run --project ~/projects/personal-projects/arrowlane \
python interop/diff_fuzz.py --exe build/aln
```

## Observed

```text
tables=1000 mutations=1000 table_mismatches=0 false_accepts=0 strict_only=94
RESULT: PASS strict_only=94
```

The `/dev/shm/al-*` count after the run is 0.

## Pass criterion

The run passes when there is no table mismatch, no false accept, and every C
rejection is typed. `strict_only` is reported, not failed. The harness prints
the four counters above and `strict_only`; it does not compute a canonical
digest on mutated frames, so the former `unverifiable` bucket no longer
applies. The 1,000 unmutated tables still compare rows, lane and all eight
column digests.

## Parameters

- Mutations are one payload bit flip. The payload CRC is repaired after each
  flip. The frame header is not mutated.
- A mutated frame compares the C verdict with the reference verdict. When both
  accept, rows and lane are compared. Column digests are not compared on the
  mutated half.
- An unmutated table compares rows, lane and all eight column digests.
- Lanes are `json`, `ipc` and `ipc-zstd`. The `shm` lane is excluded because
  the C CLI has no `shm` unpack path. It is covered by `tests/test_shm.c` and
  the `shm-roundtrip` verb.
- Rows per table are 1, 2, 7, 33 and 200. Empty tables would leave no payload
  byte to mutate.
- The result is a sample of 1,000 cases. It is a probability, not a proof.

## The three false accepts, fixed

| Case | Lane | Fixture | Defect | Rule now enforced | Test |
|---|---|---|---|---|---|
| 484 | ipc | `7173da8491f229b071998da47de05f5a1fa13657386c7f40e0825b3c221c06a2` | Schema table's `vtable_bytes` grew from 8 to 264 and overlapped the table at offset 36 | Vtable and table ranges must be disjoint in either direction (`src/aln_flatbuf.c`) | `ok 67 - differential reject 484` |
| 620 | ipc-zstd | `b446e49c82b776f789a9e6166760d5c1cf3b7c2a673dde6d48fbb21398670eb4` | Buffer offset changed from 56 to 51 | Every IPC buffer offset must be 8-byte aligned (`buffer_ok`, `src/aln_ipc_read.c`) | `ok 68 - differential reject 620` |
| 636 | json | `56a4535e96f1c909fb6b8987e3034621e3d5f87cf2e1a73f18e8f5ce7c414016` | A newline was replaced by raw byte `0x02` | Raw control bytes are rejected before NDJSON parsing (`src/aln_json_read.c`) | `ok 69 - differential reject 636` |

The fixtures are in `tests/fixtures/mutations/`. The regression tests are in
`tests/test_diff_corpus.c`, registered in `tests/main.c`.

## Strict-only rejections

`strict_only=94` means the C rejects a mutated frame that the reference
accepts. These are intentional strictness under the pass criterion. They were
classified by rejection site at `ec8656d`; the line numbers below come from an
instrumented build and are approximate. Individual review of the 94 frames was
not performed.

| Rule | Count | Instrumented site |
|---|---:|---|
| String offsets not monotonic | 22 | `ipc_fail:273` |
| Validity buffer outside the declared body | 21 | `ipc_fail:126` |
| Node length or null count differs from rows | 17 | `ipc_fail:120` |
| Validity bitmap zero count differs from null count | 15 | `ipc_fail:153` |
| Schema or header rejection | 10 | 5 `bad schema`, 5 `bad header` |
| String data length outside the data buffer | 3 | `ipc_fail:280` |
| IPC stream rejection | 2 | `bad IPC stream` |
| IPC header rejection | 1 | `ipc_fail:71` |
| Decimal or width guard | 1 | `ipc_fail:237` |
| String offset guard | 1 | `ipc_fail:260` |
| Unsupported type | 1 | `unsupported` |
| **Total** | **94** | |

## Stub run

```text
uv run --project ~/projects/personal-projects/arrowlane \
python interop/diff_fuzz.py --exe /bin/true --cases 5
tables=0 mutations=0 table_mismatches=5 false_accepts=0 strict_only=0
  case 0 lane json: C exit 0 with no JSON report
  ...
RESULT: FAIL
```

The stub fails cleanly with five `C exit 0 with no JSON report` lines. It does
not crash.

## IPC framing evidence boundary

The gate's `18 of 18 buffers identical` and `table equal True` compare
record-batch buffers and decoded values. They are not a whole-stream byte
identity claim. `tests/fixtures/fixture3.ipc` is 1,216 bytes. No byte-identity
claim is made for the C IPC stream.

## Deviations from the plan

- The plan's single counter `mismatches=0` is superseded by the no-false-accept
  criterion. The harness separates `table_mismatches`, `false_accepts` and
  `strict_only`, and repairs the CRC after every flip.
- The plan lists four lanes. The run uses three because the C CLI has no `shm`
  unpack path.
- The plan includes `rows=0`. The run uses 1, 2, 7, 33 and 200 so every table
  has a payload byte.
- The plan expected a single verdict per mutation. The run reports table
  mismatch, false accept, strict-only and typed rejection separately.
- The 484/620/636 fixes are false-accept fixes. The 94 strict-only frames are
  C-rejects-reference-accepts. The two groups are not the same.
- The regression tests originally leaked the header schema because
  `aln_ipc_decode` clears the schema object it receives. `ec8656d` fixes the
  test ownership. The suite and ASan both pass at `checks=40177`.
- Mutated values are not digested. The oracle's `Decimal.scaleb` rounding makes
  some out-of-precision `amount` digests unreproducible, so the harness does
  not compare them on the mutated half.

## Verification state

Q13 is VERIFIED at `ec8656d`: 1,000 unmutated tables match all eight digests;
1,000 mutations give no table mismatch and no false accept; every C rejection
is typed; the strict-only count is 94. Q12 is NOT RUN because CBMC 6.11.0
cannot parse C23 `static constexpr`. Q14, Q15 and Q16 are Tasks 34, 35 and 36
and remain NOT RUN.
