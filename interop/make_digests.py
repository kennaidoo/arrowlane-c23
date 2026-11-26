#!/usr/bin/env python3
"""Write one line per column: name, tab, CRC32 of the canonical bytes."""

from __future__ import annotations

import sys
from pathlib import Path

import pyarrow as pa

sys.path.insert(0, str(Path(__file__).resolve().parent))
from canonical import column_crc32  # noqa: E402
from fixture import fixture_table  # noqa: E402


def write(rows: int, path: Path) -> None:
    table = fixture_table(rows)
    lines = []
    for name in table.column_names:
        lines.append(f"{name}\t{column_crc32(table[name]):08x}\n")
    path.write_text("".join(lines), encoding="ascii")


def write_ipc(path: Path) -> None:
    table = fixture_table(3)
    sink = pa.BufferOutputStream()
    with pa.ipc.new_stream(sink, table.schema) as writer:
        writer.write_table(table)
    path.write_bytes(sink.getvalue().to_pybytes())


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    out = root / "tests" / "fixtures"
    out.mkdir(parents=True, exist_ok=True)
    write(3, out / "digests_3.txt")
    write(500, out / "digests_500.txt")
    write_ipc(out / "fixture3.ipc")
    print("wrote tests/fixtures/digests_3.txt, digests_500.txt and fixture3.ipc")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
