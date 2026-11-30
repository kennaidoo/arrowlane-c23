# Performance

## Host and date

| Item | Value |
|---|---|
| Host | Linux 7.2.15-4-omarchy x86_64 |
| CPU | AMD Ryzen 7 5800X3D 8-Core Processor |
| Compiler | gcc (GCC) 16.2.1 20260810 |
| Date | 2026-11-26 21:25 UTC |
| Command | `./build/aln bench --rows 200000 --repeats 5 --json` |

## Baseline

| Lane | encode median ms | decode median ms | wire bytes |
|---|---:|---:|---:|
| json | 366.537 | 164.736 | 42,505,780 |
| ipc | 11.254 | 6.208 | 12,670,877 |
| ipc-zstd | 24.198 | 12.960 | 1,608,743 |

`wire_bytes` is the full frame length: the 38 byte prefix, the header and the
payload. The figures are medians of five repeats on one host.

These numbers are not comparable to `arrowlane-cpp` until both implementations
run on the same host in the same round. See `optimisation.md` for the noise
calibration and the candidate dispositions.

## Gate

The committed baseline is `bench/baseline.json`, recorded on this host on
2026-11-30 with:

```bash
./build/aln bench --rows 200000 --repeats 5 --json
```

The table above records the 2026-11-26 measurement. The gate uses the committed
JSON, which is the authority.

The gate compares a fresh run with the baseline:

- median ratio at most 1.15 for each lane and phase;
- high ratio at most 1.25;
- peak RSS at or under `rss_cap_kb`, which is 1.25 times the recorded peak
  rounded up to the next MiB.

Command: `python3 scripts/perf_gate.py bench/baseline.json build/bench-current.json`

A different host needs a new baseline and a commit that states the host and
the measured numbers.
