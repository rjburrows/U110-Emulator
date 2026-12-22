"""Private release gate. Compare alternating, matched runs on the same machine."""
import argparse
import csv
import math
import statistics
import sys
from pathlib import Path


def evaluate(rows, limit=10):
    data = {}
    for row in rows:
        n = int(row["instances"])
        trial = int(row["trial"])
        name = row["build"]
        key = n, trial, name
        if (key in data or n not in (1, 4, 8, 16) or name not in ("baseline", "candidate")
                or [row[k] for k in ("rate", "frames", "parts", "channels", "editor")]
                != ["48000", "128", "6", "8", "closed"]):
            raise ValueError("Expected paired --multi-only results")
        cpu = float(row["cpu_pct_one_core"])
        if not math.isfinite(cpu) or cpu <= 0 or int(row["blocks"]) < 512:
            raise ValueError("Invalid CPU measurement or short run")
        data[key] = (cpu, int(row["blocks"]))
    trials = sorted({trial for _, trial, _ in data})
    if len(trials) < 3 or len(data) != 8 * len(trials) or len({v[1] for v in data.values()}) != 1:
        raise ValueError("Need at least three complete matching trials")
    failed = []
    for n in (1, 4, 8, 16):
        values = [[data[n, t, build][0] for t in trials] for build in ("baseline", "candidate")]
        before, after = map(statistics.median, values)
        change = (after / before - 1) * 100
        print(f"{n:2} instances  {before:.2f}% -> {after:.2f}% of one core  ({change:+.2f}%)")
        if after > before * (1 + limit / 100):
            failed.append(n)
    return failed


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("comparison", type=Path)
    args = parser.parse_args()
    with args.comparison.open(newline="") as stream:
        failed = evaluate(csv.DictReader(stream))
    if failed:
        sys.exit(f"CPU regression above 10% at {failed} instances")
