#!/usr/bin/env python3
"""Render a sample to a PPM and compare it against a golden reference."""

import argparse
import pathlib
import subprocess
import sys

import compare


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sample", required=True)
    parser.add_argument("--reference", required=True)
    parser.add_argument("--actual", required=True)
    parser.add_argument("--size", type=int, default=64)
    parser.add_argument("--tolerance", type=int, default=8)
    parser.add_argument("--max-diff-ratio", type=float, default=0.02)
    args = parser.parse_args()

    actual = pathlib.Path(args.actual)
    actual.parent.mkdir(parents=True, exist_ok=True)
    command = [
        args.sample,
        "--frames", "1",
        "--size", str(args.size),
        "--output", str(actual),
    ]
    rendered = subprocess.run(command)
    if rendered.returncode != 0:
        print("golden_image: sample failed", file=sys.stderr)
        return rendered.returncode

    compare_args = [
        str(actual),
        args.reference,
        "--tolerance", str(args.tolerance),
        "--max-diff-ratio", str(args.max_diff_ratio),
    ]
    original_argv = sys.argv
    try:
        sys.argv = ["compare.py"] + compare_args
        return compare.main()
    finally:
        sys.argv = original_argv


if __name__ == "__main__":
    sys.exit(main())
