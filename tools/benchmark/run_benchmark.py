#!/usr/bin/env python3
"""Startup-time benchmark / regression harness for Loom samples.

Runs a sample with ``LOOM_STARTUP_TIMING=1``, parses the Renderer init and
first-frame timings, and reports the median/min. With ``--baseline`` it fails if
the median total exceeds ``baseline * threshold``, giving a startup-time
regression gate (report-only by default, since absolute timings are
machine-dependent).

Extra arguments after the known options are forwarded to the sample, e.g.::

    run_benchmark.py --sample headless_offscreen.exe --runs 3 --frames 1
"""

import argparse
import json
import os
import re
import statistics
import subprocess
import sys
from pathlib import Path

TOTAL_RE = re.compile(r"loom startup:.*total=([0-9.]+)ms")
FIRST_RE = re.compile(r"loom startup: first frame ([0-9.]+)ms")


def run_once(sample: str, sample_args: list[str], timeout: float):
    env = dict(os.environ)
    env["LOOM_STARTUP_TIMING"] = "1"
    result = subprocess.run(
        [str(sample), *sample_args],
        capture_output=True, text=True, errors="replace", env=env,
        timeout=timeout,
    )
    if result.returncode != 0:
        raise RuntimeError(
            f"sample exited {result.returncode}:\n{result.stderr}")
    text = (result.stderr or "") + (result.stdout or "")
    total = TOTAL_RE.search(text)
    first = FIRST_RE.search(text)
    if not total:
        raise RuntimeError(
            "no startup timing found (does the sample honor "
            "LOOM_STARTUP_TIMING and call Renderer::create/createHeadless?)")
    return float(total.group(1)), (float(first.group(1)) if first else None)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--sample", required=True)
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--baseline", type=Path,
                        help="JSON file with {\"total_ms\": ...}")
    parser.add_argument("--threshold", type=float, default=2.0)
    parser.add_argument("--json-out", type=Path)
    parser.add_argument("--timeout", type=float, default=120.0)
    args, sample_args = parser.parse_known_args()

    totals: list[float] = []
    firsts: list[float] = []
    for _ in range(max(1, args.runs)):
        total, first = run_once(args.sample, sample_args, args.timeout)
        totals.append(total)
        if first is not None:
            firsts.append(first)

    total_median = statistics.median(totals)
    first_median = statistics.median(firsts) if firsts else None
    summary = (
        f"benchmark: runs={len(totals)} total_median={total_median:.1f}ms "
        f"total_min={min(totals):.1f}ms")
    if first_median is not None:
        summary += f" first_frame_median={first_median:.1f}ms"
    print(summary)

    if args.json_out:
        args.json_out.write_text(json.dumps({
            "total_ms": total_median,
            "first_frame_ms": first_median,
            "totals": totals,
        }, indent=2) + "\n", encoding="utf-8")

    if args.baseline:
        try:
            data = json.loads(args.baseline.read_text(encoding="utf-8"))
            baseline_total = float(data.get("total_ms", 0.0))
        except (OSError, ValueError, TypeError) as exc:
            print(f"benchmark: cannot read baseline: {exc}", file=sys.stderr)
            return 2
        if baseline_total > 0.0 and total_median > baseline_total * args.threshold:
            print(
                f"benchmark: REGRESSION total {total_median:.1f}ms > "
                f"{args.threshold:.1f}x baseline {baseline_total:.1f}ms",
                file=sys.stderr)
            return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
