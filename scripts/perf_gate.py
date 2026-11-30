#!/usr/bin/env python3
"""Performance and memory gate for the arrowlane bench output."""

from __future__ import annotations

import argparse
import json
import statistics
from pathlib import Path

MEDIAN_LIMIT = 1.15
MAX_LIMIT = 1.25
PHASES = ("encode_ms", "decode_ms")


def load(path: Path) -> dict:
    with path.open("r", encoding="utf-8") as handle:
        return json.load(handle)


def ratio(fresh: float, base: float) -> float:
    if base <= 0.0:
        return float("inf")
    return fresh / base


def check_shape(baseline: dict, current: dict) -> str | None:
    if baseline.get("rows") != current.get("rows"):
        return "rows"
    if baseline.get("repeats") != current.get("repeats"):
        return "repeats"
    if sorted(baseline.get("lanes", {})) != sorted(current.get("lanes", {})):
        return "lanes"
    return None


def compare(baseline: dict, current: dict) -> tuple[list[str], bool]:
    rows: list[str] = []
    ok = True
    for lane in sorted(baseline["lanes"]):
        base_lane = baseline["lanes"][lane]
        fresh_lane = current["lanes"][lane]
        for phase in PHASES:
            base_samples = base_lane.get(phase, [])
            fresh_samples = fresh_lane.get(phase, [])
            if not base_samples or not fresh_samples:
                rows.append(f"{lane} {phase} missing-samples FAIL")
                ok = False
                continue
            median_ratio = ratio(statistics.median(fresh_samples), statistics.median(base_samples))
            high_ratio = ratio(max(fresh_samples), max(base_samples))
            passed = median_ratio <= MEDIAN_LIMIT and high_ratio <= MAX_LIMIT
            ok = ok and passed
            rows.append(
                f"{lane} {phase} median_ratio={median_ratio:.3f} "
                f"high_ratio={high_ratio:.3f} {'PASS' if passed else 'FAIL'}"
            )
        peak = fresh_lane.get("peak_rss_kb")
        cap = base_lane.get("rss_cap_kb")
        if peak is None or cap is None:
            rows.append(f"{lane} rss missing-value FAIL")
            ok = False
            continue
        passed = peak <= cap
        ok = ok and passed
        rows.append(f"{lane} rss peak_kb={peak} cap_kb={cap} {'PASS' if passed else 'FAIL'}")
    return rows, ok


def record(baseline: dict, current: dict) -> None:
    for fresh_lane in current["lanes"].values():
        peak = int(fresh_lane["peak_rss_kb"])
        fresh_lane["rss_cap_kb"] = ((peak * 5 + 3) // 4 + 1023) // 1024 * 1024
    baseline.clear()
    baseline.update(current)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("current", type=Path)
    parser.add_argument("--record", action="store_true")
    args = parser.parse_args(argv)
    baseline = load(args.baseline)
    current = load(args.current)
    problem = check_shape(baseline, current)
    if problem is not None:
        print(f"RESULT: FAIL shape={problem}")
        return 1
    if args.record:
        record(baseline, current)
        with args.baseline.open("w", encoding="utf-8") as handle:
            json.dump(baseline, handle, indent=2)
            handle.write("\n")
        print(f"RESULT: RECORDED lanes={len(baseline['lanes'])}")
        return 0
    rows, ok = compare(baseline, current)
    for row in rows:
        print(row)
    print("RESULT: PASS perf=within-budget" if ok else "RESULT: FAIL perf=budget-exceeded")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
