#!/usr/bin/env python3
"""Write one line per column: name, tab, CRC32 of the canonical bytes."""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from canonical import column_crc32  # noqa: E402
from fixture import fixture_table  # noqa: E402


def write(rows: int, path: Path) -> None:
    table = fixture_table(rows)
    lines = []
    for name in table.column_names:
        lines.append(f"{name}\t{column_crc32(table[name]):08x}\n")
    path.write_text("".join(lines), encoding="ascii")


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    out = root / "tests" / "fixtures"
    out.mkdir(parents=True, exist_ok=True)
    write(3, out / "digests_3.txt")
    write(500, out / "digests_500.txt")
    print("wrote tests/fixtures/digests_3.txt and tests/fixtures/digests_500.txt")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
