#!/usr/bin/env python3
"""Cross-language wire compatibility check.

Writes a frame with the Python package, reads it with the C binary, then
writes a frame with the C binary and reads it with Python. A mismatch fails
the run. Values are compared with the canonical column digest.

Usage:
    ARROWLANE_SRC=<repo>/src python interop/check_wire.py --exe build/aln --lanes json
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from canonical import column_crc32  # noqa: E402
from fixture import fixture_table  # noqa: E402

_src = os.environ.get("ARROWLANE_SRC")
if not _src:
    sys.exit("error: set ARROWLANE_SRC to the arrowlane reference src directory")
sys.path.insert(0, _src)
import arrowlane  # noqa: E402


def run(exe: Path, args: list[str]) -> bytes:
    result = subprocess.run([str(exe), *args], capture_output=True, check=False)
    if result.returncode != 0:
        raise SystemExit(
            f"arrowlane-c23 {args} failed rc={result.returncode}\n"
            f"stdout={result.stdout[:2000]!r}\nstderr={result.stderr[:2000]!r}"
        )
    return result.stdout


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--rows", type=int, default=500)
    parser.add_argument("--lanes", default="json,ipc,ipc-zstd")
    args = parser.parse_args()
    if not args.exe.exists():
        raise SystemExit(f"binary not found: {args.exe}")

    table = fixture_table(args.rows)
    failures: list[str] = []
    lanes = [lane for lane in args.lanes.split(",") if lane]

    with tempfile.TemporaryDirectory() as raw_tmp:
        tmp = Path(raw_tmp)

        for lane in lanes:
            # Direction 1: Python writes, C reads.
            wire = arrowlane.pack(table, lane=lane)
            path = tmp / f"py-{lane}.aln"
            path.write_bytes(wire)
            out = run(args.exe, ["unpack", str(path), "--json"])
            payload = json.loads(out)
            if payload["rows"] != table.num_rows:
                failures.append(f"py->c {lane}: rows {payload['rows']} != {table.num_rows}")
            if payload["lane"] != lane:
                failures.append(f"py->c {lane}: lane read as {payload['lane']}")
            if payload["columns"] != len(table.column_names):
                failures.append(f"py->c {lane}: column count differs")
            for index, name in enumerate(table.column_names):
                want = column_crc32(table[name])
                got = payload["schema"][index]["crc32"]
                if got != want:
                    failures.append(f"py->c {lane}: column {name} digest {got} != {want}")

            # Direction 2: C writes, Python reads.
            path = tmp / f"c-{lane}.aln"
            run(
                args.exe,
                ["pack", "--lane", lane, "--rows", str(args.rows), "--out", str(path)],
            )
            if not path.exists():
                failures.append(f"c->py {lane}: no file written")
                continue
            try:
                out_table = arrowlane.unpack(path.read_bytes())
            except Exception as exc:  # noqa: BLE001 - report any decode failure
                failures.append(f"c->py {lane}: python could not read it: {exc}")
                continue
            if out_table.num_rows != table.num_rows:
                failures.append(f"c->py {lane}: rows {out_table.num_rows} != {table.num_rows}")
            if out_table.schema != table.schema:
                failures.append(f"c->py {lane}: schema differs\n{out_table.schema}\n{table.schema}")
            else:
                for column in table.column_names:
                    if not out_table[column].equals(table[column]):
                        failures.append(f"c->py {lane}: column {column} differs")
                        break

    if failures:
        print("FAIL")
        for line in failures:
            print(f"  {line}")
        return 1
    print(
        f"OK: {args.rows} rows, {len(lanes)} lane"
        f"{'' if len(lanes) == 1 else 's'}, both directions, "
        "values and schema identical"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
