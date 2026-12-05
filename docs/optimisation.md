# Measured optimisation round

## Host and date

| Item | Value |
|---|---|
| Host | Linux 7.2.15-4-omarchy x86_64 |
| CPU | AMD Ryzen 7 5800X3D 8-Core Processor |
| Compiler | gcc (GCC) 16.2.1 20260810 |
| Date | 2026-11-26 21:25 UTC |
| Command | `./build/aln bench --rows 200000 --repeats 5 --json` |

## Baseline

```json
{"rows":200000,"repeats":5,"lanes":{"json":{"encode_ms":[366.114926,365.938178,366.905155,366.537168,366.588238],"decode_ms":[164.736170,165.324795,164.691299,164.493907,165.589343],"wire_bytes":42505780},"ipc":{"encode_ms":[13.088484,7.488976,11.325207,11.153280,11.253641],"decode_ms":[9.824862,6.203729,6.176757,6.279263,6.208157],"wire_bytes":12670877},"ipc-zstd":{"encode_ms":[28.093155,23.906677,23.877491,24.197710,24.439489],"decode_ms":[12.960099,12.752334,13.106298,13.297892,12.917037],"wire_bytes":1608743}}}
```

`wire_bytes` is the full frame length: the 38 byte prefix, the header and the
payload.

| Lane | encode median ms | decode median ms | wire bytes |
|---|---:|---:|---:|
| json | 366.537 | 164.736 | 42,505,780 |
| ipc | 11.254 | 6.208 | 12,670,877 |
| ipc-zstd | 24.198 | 12.960 | 1,608,743 |

## Noise calibration

The bench warms each lane once, then times the repeats. The ratio script
compares a second run against the first.

5 repeats:

| Lane | Phase | Median | Range | Verdict |
|---|---|---:|---|---|
| json | encode | 0.996 | [0.988, 1.047] | REJECT |
| json | decode | 0.991 | [0.984, 1.003] | REJECT |
| ipc | encode | 0.915 | [0.902, 1.006] | REJECT |
| ipc | decode | 1.021 | [0.979, 1.036] | REGRESSION |
| ipc-zstd | encode | 1.004 | [0.935, 1.023] | REGRESSION |
| ipc-zstd | decode | 1.004 | [0.975, 1.015] | REGRESSION |

20 repeats:

| Lane | Phase | Median | Range | Verdict |
|---|---|---:|---|---|
| json | encode | 0.991 | [0.974, 1.003] | REJECT |
| json | decode | 0.994 | [0.959, 1.007] | REJECT |
| ipc | encode | 1.008 | [0.950, 1.302] | REGRESSION |
| ipc | decode | 0.943 | [0.930, 1.008] | REJECT |
| ipc-zstd | encode | 0.980 | [0.916, 1.039] | REJECT |
| ipc-zstd | decode | 0.987 | [0.963, 1.054] | REJECT |

The JSON lane is stable at about 1 percent. The IPC encode lane is not: the
20 repeat median is 1.008 and the range reaches 1.302. The plan rule
(median at or under 0.90, high below 1.0) cannot be applied to that lane at
this repeat count. A 10 percent change on the JSON lane is measurable; a
10 percent change on the fast lanes is not with this bench.

## Candidates

| Candidate | Status | Evidence |
|---|---|---|
| C1 escape table | not run | `aln_json_string` is a per byte switch. The name column is about 7 bytes per row; the JSON encode is dominated by `aln_format_double`. A 256 entry class table would need its own class test. No 10 percent hypothesis. |
| C2 base64 unroll | not applicable | `src/aln_base64.c` already processes three bytes per iteration (`while (index + 3 <= len)`). |
| C3 integer fast path | not run | One `snprintf` per `id` row; predicted below the 10 percent threshold. |
| C4 IPC arena | not run | IPC encode base against base median is 1.008 with range [0.950, 1.302]; the bench cannot resolve 10 percent on that lane. |
| C5 header append | not applicable | `aln_header_write` emits into the caller's buffer with `snprintf`; there is no 64 KiB stack scratch. |
| Double formatter | not attempted | It is the measured hot path and is not in the plan's candidate list. A future round must target it. |

## Decision

No code was adopted. The rule is that a hot path changes only after a same
round 10 percent median win. No candidate has that evidence.

The candidate sweep is not claimed complete: only the baseline and the noise
floor were measured. The candidate list is defective:

- C2 is already three bytes per iteration.
- C5 has no 64 KiB stack scratch; the caller supplies the header buffer.
- C1 and C3 touch small parts of a JSON row.
- C4 is hidden by fast lane noise.
- The measured hot path, `aln_format_double`, is missing.

The byte guard is `make test` (40,177 checks, goldens and digests) plus the CLI
payload hash. `scripts/ratio.py` compares times only; it cannot prove bytes.

The next optimisation round must target `aln_format_double` and use a stable
fast lane measurement.

Coverage: `make coverage` rebuilds with gcov instrumentation, runs the suite, and prints one
aggregate line with a 70 percent floor. It measured 74.25 percent, 2,633 of
3,546 lines under `src/`. It begins with `make clean`, so it discards the current build, and it
counts only rows for files under `src/`; gcov also prints a grand-total row that would
otherwise double the counts. A `-O0` build with `--coverage` fails under `_FORTIFY_SOURCE` with
`-Werror=cpp`, so the target pins `-O1`.

## Rejected remedies

These were measured and rejected. Do not repeat them.

- A `mallopt`, `M_MMAP_THRESHOLD` or `M_TRIM_THRESHOLD` call in the library. A library must not
  set process-global allocator policy. Measured slower: `mmap_threshold=134217728` gave 14.4 ms
  and `trim_threshold=268435456` gave 18.3 ms.
- Reusing one static body buffer across calls. It improves the bench loop only, gives a one-shot
  process nothing, and invalidates the baseline.
- An exact size pre-reserve for the IPC body. It measured 13.76 ms against a 13.70 ms control,
  inside the noise band.
- A fixed size pre-reserve for `body`. It wins at one size and loses at another. The right size
  depends on the row count, and a 32 MiB reserve measured worse than no change.
- A frame pre-reserve in `aln_lanes.c`. It measured 17.75 to 17.80 ms, worse than the control.
