#!/usr/bin/env python3
"""Render a sample to a PPM and compare it against a golden reference."""

import argparse
import pathlib
import shlex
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
    parser.add_argument("--sample-args", default="",
                        help="Additional sample arguments, shell-split")
    args = parser.parse_args()

    actual = pathlib.Path(args.actual)
    actual.parent.mkdir(parents=True, exist_ok=True)
    extra_args = shlex.split(args.sample_args)
    command = [
        args.sample,
        "--frames", "1",
        "--size", str(args.size),
        "--output", str(actual),
        *extra_args,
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
