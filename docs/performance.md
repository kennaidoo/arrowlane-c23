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
