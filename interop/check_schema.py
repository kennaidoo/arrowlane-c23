#!/usr/bin/env python3
"""Read a schema message and print the pyarrow schema."""

from __future__ import annotations

import sys
from pathlib import Path

import pyarrow as pa


def main() -> int:
    data = Path(sys.argv[1]).read_bytes()
    schema = pa.ipc.read_schema(pa.BufferReader(data))
    print(schema)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
