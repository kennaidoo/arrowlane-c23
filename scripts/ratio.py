#!/usr/bin/env python3
"""Report the candidate over baseline ratio per lane and phase."""

from __future__ import annotations

import argparse
import json
import statistics
from pathlib import Path


def load(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    base = load(args.baseline)
    cand = load(args.candidate)
    if base["repeats"] != cand["repeats"]:
        print("FAIL: repeat counts differ")
        return 1
    regressions = 0
    for lane, entry in base["lanes"].items():
        for phase in ("encode_ms", "decode_ms"):
            pairs = zip(entry[phase], cand["lanes"][lane][phase], strict=True)
            ratios = [candidate / reference for reference, candidate in pairs]
            median = statistics.median(ratios)
            low = min(ratios)
            high = max(ratios)
            if median <= 0.90 and high < 1.0:
                verdict = "ADOPT"
            elif median > 1.0:
                verdict = "REGRESSION"
                regressions += 1
            else:
                verdict = "REJECT"
            print(
                f"{lane:9s} {phase:9s} median={median:.3f} "
                f"range=[{low:.3f},{high:.3f}] {verdict}"
            )
    return 1 if regressions else 0


if __name__ == "__main__":
    raise SystemExit(main())
