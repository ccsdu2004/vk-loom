#!/usr/bin/env python3
"""Compare the configured build toolchain against the ABI support baseline."""

import argparse
import sys
from pathlib import Path


def read_pairs(path: Path) -> dict[str, str]:
    data = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        data[key.strip()] = value.strip()
    return data


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--actual", type=Path, required=True)
    parser.add_argument("--baseline", type=Path, required=True)
    args = parser.parse_args()
    actual = read_pairs(args.actual)
    expected = read_pairs(args.baseline)
    mismatches = []
    for key in sorted(expected):
        want = expected[key]
        got = actual.get(key)
        if key == "compiler_version":
            if not (got or "").startswith(want):
                mismatches.append((key, want + "*", got))
        elif got != want:
            mismatches.append((key, want, got))
    if mismatches:
        print("abi_toolchain: toolchain does not match the ABI matrix:",
              file=sys.stderr)
        for key, want, got in mismatches:
            print(f"  {key}: expected {want!r}, got {got!r}", file=sys.stderr)
        print("Re-validate ABI and update test/abi/toolchain_baseline.txt.",
              file=sys.stderr)
        return 1
    print("abi_toolchain: configured toolchain matches the ABI matrix")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
