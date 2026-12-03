#!/usr/bin/env python3
"""Differential fuzz: the C binary against the Python reference.

Part 1: build random tables with pyarrow, encode with the reference, and require
the C binary to report the same rows, lane and column digests.

Part 2: mutate one payload bit, repair the frame CRC, and compare the decode
verdict. The C must never accept a frame the reference rejects. Every C
rejection must be a typed error. Every frame both sides accept must agree on
rows and lane. Column digests are compared only on the 1,000 unmutated tables:
a mutated decimal can fall outside the declared precision, where the Python
canonical digest rounds and the C raw digest is exact. A C rejection of a frame
the reference accepts is reported as a strict-only rejection, not as a false
accept.

The C CLI does not implement the shm unpack interface, so the lane list here
has three lanes. The shm lane is covered by tests/test_shm.c and the
shm-roundtrip verb. Rows are non-empty so every case has a payload to mutate.
"""

from __future__ import annotations

import argparse
import datetime
import json
import os
import random
import struct
import subprocess
import sys
import tempfile
import zlib
from decimal import Decimal
from pathlib import Path

import pyarrow as pa

SRC = os.environ.get(
    "ARROWLANE_SRC", str(Path(__file__).resolve().parents[2] / "arrowlane" / "src")
)
sys.path.insert(0, SRC)
sys.path.insert(0, str(Path(__file__).resolve().parent))

import arrowlane  # noqa: E402
from canonical import column_crc32  # noqa: E402

LANES = ("json", "ipc", "ipc-zstd")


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


def typed_rejection(result: subprocess.CompletedProcess) -> bool:
    return result.returncode == 1 and result.stderr.startswith(b"error: ")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--cases", type=int, default=1000)
    parser.add_argument("--seed", type=int, default=20261125)
    parser.add_argument("--debug", action="store_true")
    parser.add_argument("--save-dir", type=Path, default=None,
                        help="write mismatching frames here for triage")
    args = parser.parse_args()
    rng = random.Random(args.seed)
    table_mismatches: list[str] = []
    false_accepts: list[str] = []
    strict_only: list[str] = []
    tables = 0
    mutations = 0

    def add_debug(case: int, detail: str, mutated: bytearray,
                  result: subprocess.CompletedProcess, reference_error: str,
                  bucket: list[str]) -> str:
        if args.debug and len(bucket) < 5:
            saved = Path(f"/tmp/diff-mutation-{case}.aln")
            saved.write_bytes(bytes(mutated))
            detail += (
                f" saved={saved} c_stderr={result.stderr[:300]!r} "
                f"reference_error={reference_error[:300]!r}"
            )
        return detail

    with tempfile.TemporaryDirectory() as raw_tmp:
        tmp = Path(raw_tmp)
        for case in range(args.cases):
            rows = rng.choice((1, 2, 7, 33, 200))
            table = random_table(rng, rows)
            lane = LANES[case % len(LANES)]
            try:
                wire = arrowlane.pack(table, lane=lane)
            except Exception:
                continue
            path = tmp / f"c{case}.aln"
            path.write_bytes(wire)
            result = run(args.exe, ["unpack", str(path), "--json"])
            if result.returncode != 0:
                table_mismatches.append(
                    f"case {case} lane {lane}: C rejected a valid frame: "
                    f"rc={result.returncode} stderr={result.stderr[:200]!r}"
                )
                continue
            try:
                report = json.loads(result.stdout)
            except json.JSONDecodeError:
                table_mismatches.append(f"case {case} lane {lane}: C exit 0 with no JSON report")
                continue
            if report["rows"] != rows or report["lane"] != lane:
                table_mismatches.append(f"case {case} lane {lane}: rows or lane differ")
                continue
            table_ok = True
            for index, name in enumerate(table.column_names):
                if report["schema"][index]["crc32"] != column_crc32(table[name]):
                    table_mismatches.append(f"case {case} lane {lane}: column {name} digest differs")
                    table_ok = False
                    break
            if not table_ok:
                continue
            tables += 1

            # Mutation: flip one payload bit and repair the CRC. A header mutation
            # is not used, because a changed header schema is a different question.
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
                reference_table = arrowlane.unpack(bytes(mutated))
                reference = True
                reference_error = ""
            except Exception as exc:
                reference_table = None
                reference = False
                reference_error = str(exc)
            mpath = tmp / f"m{case}.aln"
            mpath.write_bytes(bytes(mutated))
            result_m = run(args.exe, ["unpack", str(mpath), "--json"])
            verdict = result_m.returncode == 0
            if verdict and not reference:
                detail = (
                    f"mutation {case} lane {lane} offset {at} payload_len {payload_len}: "
                    f"C=True reference=False reference_error={reference_error[:200]!r}"
                )
                if args.save_dir is not None:
                    args.save_dir.mkdir(parents=True, exist_ok=True)
                    (args.save_dir / f"{case}.aln").write_bytes(bytes(mutated))
                false_accepts.append(
                    add_debug(case, detail, mutated, result_m, reference_error, false_accepts)
                )
            elif not verdict and reference:
                if not typed_rejection(result_m):
                    table_mismatches.append(
                        f"mutation {case} lane {lane}: C rejection is not a typed error: "
                        f"rc={result_m.returncode} stderr={result_m.stderr[:200]!r}"
                    )
                else:
                    detail = (
                        f"mutation {case} lane {lane} offset {at} payload_len {payload_len}: "
                        f"C=False reference=True"
                    )
                    if args.save_dir is not None:
                        strict_dir = args.save_dir / "strict"
                        strict_dir.mkdir(parents=True, exist_ok=True)
                        (strict_dir / f"{case}.aln").write_bytes(bytes(mutated))
                    strict_only.append(
                        add_debug(case, detail, mutated, result_m, reference_error, strict_only)
                    )
            elif not verdict and not reference:
                if not typed_rejection(result_m):
                    table_mismatches.append(
                        f"mutation {case} lane {lane}: C rejection is not a typed error: "
                        f"rc={result_m.returncode} stderr={result_m.stderr[:200]!r}"
                    )
            else:
                if reference_table is None:
                    table_mismatches.append(f"mutation {case}: reference table is missing")
                else:
                    try:
                        report_m = json.loads(result_m.stdout)
                    except json.JSONDecodeError:
                        table_mismatches.append(
                            f"mutation {case}: C exit 0 with no JSON report"
                        )
                    else:
                        if report_m["rows"] != reference_table.num_rows:
                            table_mismatches.append(f"mutation {case}: rows differ")
                        elif report_m["lane"] != lane:
                            table_mismatches.append(f"mutation {case}: lane differs")
            mutations += 1

    print(
        f"tables={tables} mutations={mutations} "
        f"table_mismatches={len(table_mismatches)} "
        f"false_accepts={len(false_accepts)} strict_only={len(strict_only)}"
    )
    for line in (table_mismatches + false_accepts + strict_only)[:20]:
        print(f"  {line}")
    if table_mismatches or false_accepts:
        print("RESULT: FAIL")
        return 1
    print(f"RESULT: PASS strict_only={len(strict_only)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
