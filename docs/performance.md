# Performance

## Host and date

| Item | Value |
|---|---|
| Host | Linux 7.3.6-11-omarchy x86_64 |
| CPU | AMD Ryzen 7 5800X3D 8-Core Processor |
| Compiler | gcc (GCC) 16.2.1 20260810 |
| glibc | 2.44+r78+gfcfb867c58ab-1 |
| libzstd | 1.6.0 |
| Date | 2026-12-05 16:31 UTC |
| Command | `./build/aln bench --rows 200000 --repeats 5 --json` |

## Baseline

| Lane | encode median ms | decode median ms | wire bytes |
|---|---:|---:|---:|
| json | 374.057 | 206.379 | 42,505,780 |
| ipc | 13.776 | 6.754 | 12,670,877 |
| ipc-zstd | 24.540 | 15.533 | 1,608,743 |

`wire_bytes` is the full frame length: the 38 byte prefix, the header and the
payload. The figures are medians of five repeats on one host.

These numbers are not comparable to `arrowlane-cpp` until both implementations
run on the same host in the same round. See `optimisation.md` for the noise
calibration and the candidate dispositions.

### 2026-12-05 re-record

The baseline was re-recorded after a toolchain upgrade, not after a code
change. `git log` shows no change to `src/`, `include/`, `tests/` or `Makefile`
between the previous baseline commit and `HEAD`. Pacman upgraded these packages
on 2026-12-05:

| Package | Before | After |
|---|---|---|
| glibc | 2.44+r50+g1848099f063e-1 | 2.44+r78+gfcfb867c58ab-1 |
| zstd | 1.5.7-3 | 1.6.0-1 |
| linux-omarchy | 7.2.15-4 | 1:7.3.6-11 |
| clang | 23.1.3-4 | 23.1.5-1 |

Two lane and phase pairs moved with the toolchain:

| Lane | Phase | Old median ms | New median ms | Ratio |
|---|---|---:|---:|---:|
| ipc | encode | 10.302 | 13.776 | 1.33 |
| ipc-zstd | decode | 13.078 | 15.533 | 1.19 |

Both changes are library behaviour, not a code regression. The proof is that the
baseline commit `ab2f79e` rebuilt from a clean checkout with today's compiler,
glibc and zstd measures the same values as `HEAD`: ipc encode medians 13.65 and
13.76 ms, ipc-zstd decode 15.49 and 15.51 ms.

The ipc encode shape also names the cause. The first repeat stays at 7.08 ms in
both builds, and only the later repeats slow down. glibc raises its dynamic mmap
threshold as the body buffer grows, so later appends copy instead of moving the
mapping. Two candidate fixes were built, measured and rejected: an exact size
pre-reserve for the IPC body, and a frame pre-reserve in `aln_lanes.c`. Both
measured inside the 1 percent noise band, so neither was kept.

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
