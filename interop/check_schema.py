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
