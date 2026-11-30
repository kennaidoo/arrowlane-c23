import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))

import perf_gate


def document(scale: float = 1.0, peak: int = 100_000) -> dict:
    return {
        "rows": 3,
        "repeats": 2,
        "lanes": {
            "json": {
                "encode_ms": [10.0 * scale, 10.0 * scale],
                "decode_ms": [20.0 * scale, 20.0 * scale],
                "wire_bytes": 606,
                "peak_rss_kb": peak,
                "rss_cap_kb": 131_072,
            },
            "ipc": {
                "encode_ms": [5.0, 5.0],
                "decode_ms": [6.0, 6.0],
                "wire_bytes": 500,
                "peak_rss_kb": peak,
                "rss_cap_kb": 131_072,
            },
        },
    }


class PerfGateTests(unittest.TestCase):
    def test_compare_passes_within_budget(self) -> None:
        rows, ok = perf_gate.compare(document(), document())
        self.assertTrue(ok)
        self.assertEqual(len(rows), 6)
        self.assertTrue(all("PASS" in row for row in rows))

    def test_compare_fails_on_median_slowdown(self) -> None:
        _, ok = perf_gate.compare(document(), document(scale=1.2))
        self.assertFalse(ok)

    def test_compare_fails_on_peak_rss(self) -> None:
        current = document()
        for lane in current["lanes"].values():
            lane["peak_rss_kb"] = 131_073
        _, ok = perf_gate.compare(document(), current)
        self.assertFalse(ok)

    def test_check_shape_rejects_rows(self) -> None:
        current = document()
        current["rows"] = 4
        self.assertEqual(perf_gate.check_shape(document(), current), "rows")

    def test_record_sets_cap_to_next_mib(self) -> None:
        current = document(peak=100_000)
        for lane in current["lanes"].values():
            lane.pop("rss_cap_kb")
        baseline = {}
        perf_gate.record(baseline, current)
        self.assertEqual(baseline["lanes"]["json"]["rss_cap_kb"], 125_952)


if __name__ == "__main__":
    unittest.main()
