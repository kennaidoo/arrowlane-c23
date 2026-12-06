#!/usr/bin/env python3
"""Aggregate gcov per-file rows into one RESULT line.

gcov prints one row per file, then a grand-total row with no File line before
it. Summing every row counts the project twice, so read only rows that follow
a File line, and only files under src/.
"""

import re
import sys

MINIMUM = 70.0
paths = [a for a in sys.argv[1:] if not a.startswith("--min=")]
minimum = next(
    (float(a.split("=", 1)[1]) for a in sys.argv[1:] if a.startswith("--min=")),
    MINIMUM,
)
path = paths[0] if paths else "full.txt"

hit = 0
total = 0
current = None
with open(path, encoding="utf-8") as handle:
    for line in handle:
        found = re.match(r"File '([^']+)'", line)
        if found:
            current = found.group(1)
            continue
        count = re.match(r"Lines executed:([\d.]+)% of (\d+)", line.strip())
        if count and current is not None:
            if current.startswith("src/"):
                hit += round(float(count.group(1)) / 100.0 * int(count.group(2)))
                total += int(count.group(2))
            current = None
if total == 0:
    print("RESULT: FAIL coverage=no-gcov-lines")
    sys.exit(1)
pct = 100.0 * hit / total
if pct < minimum:
    print(f"RESULT: FAIL coverage pct={pct:.2f} below min={minimum:.2f}")
    sys.exit(1)
print(f"RESULT: PASS coverage lines={hit}/{total} pct={pct:.2f}")
