#!/usr/bin/env python3
"""ABI symbol regression check for the published DLL surface.

The manifest lists published export symbols that a previously built consumer
may link against. This check asserts every listed symbol is still exported by
the current DLL. Adding exports is allowed (ABI-compatible); removing or
renaming a required symbol is a regression and fails.

The exact export set is separately guarded by check_exports.py (hash baseline),
which forces review of any change. This check encodes the stronger "do not drop
these symbols" contract that must survive even a deliberate baseline update.
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

EXPORT_RE = re.compile(r"^\s+\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\S+)(?:\s+=.*)?$")


def read_exports(dumpbin: Path, dll: Path) -> set[str]:
    result = subprocess.run(
        [str(dumpbin), "/nologo", "/exports", str(dll)],
        check=False,
        capture_output=True,
        text=True,
        errors="replace",
    )
    if result.returncode != 0:
        raise RuntimeError(result.stderr or result.stdout)
    names: set[str] = set()
    for line in result.stdout.splitlines():
        match = EXPORT_RE.match(line)
        if match:
            names.add(match.group(1))
    return names


def read_required(path: Path) -> list[str]:
    required: list[str] = []
    for raw in path.read_text(encoding="utf-8-sig").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        required.append(line)
    return required


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--dumpbin", type=Path, required=True)
    parser.add_argument("--dll", type=Path, required=True)
    parser.add_argument("--required", type=Path, required=True)
    args = parser.parse_args()

    exported = read_exports(args.dumpbin, args.dll)
    required = read_required(args.required)
    missing = [symbol for symbol in required if symbol not in exported]

    if missing:
        print(
            "abi_symbol_regression: required symbols are no longer exported "
            f"({len(missing)} of {len(required)}):",
            file=sys.stderr,
        )
        for symbol in missing[:40]:
            print(f"  {symbol}", file=sys.stderr)
        if len(missing) > 40:
            print(f"  ... and {len(missing) - 40} more", file=sys.stderr)
        print(
            "Restore the symbols or, after a deliberate ABI review, update "
            f"{args.required}.",
            file=sys.stderr,
        )
        return 1

    print(
        f"abi_symbol_regression: all {len(required)} required symbols exported"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
