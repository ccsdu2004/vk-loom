#!/usr/bin/env python3
"""Check the exported symbol set of the Windows core DLL.

The baseline stores a hash and the export count. Any added or removed export
changes the hash, forcing the author to review the symbol diff and update the
baseline deliberately.
"""

import argparse
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

EXPORT_RE = re.compile(r"^\s+\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\S+)(?:\s+=.*)?$")


def read_exports(dumpbin: Path, dll: Path) -> list[str]:
    result = subprocess.run(
        [str(dumpbin), "/nologo", "/exports", str(dll)],
        check=False,
        capture_output=True,
        text=True,
        errors="replace",
    )
    if result.returncode != 0:
        raise RuntimeError(result.stderr or result.stdout)
    names = []
    for line in result.stdout.splitlines():
        match = EXPORT_RE.match(line)
        if match:
            names.append(match.group(1))
    return sorted(names)


def digest(names: list[str]) -> str:
    payload = "\n".join(names).encode("utf-8")
    return hashlib.sha256(payload).hexdigest()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--dumpbin", type=Path, required=True)
    parser.add_argument("--dll", type=Path, required=True)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--library", default="loom")
    parser.add_argument("--config", default="release")
    parser.add_argument("--update", action="store_true")
    args = parser.parse_args()

    names = read_exports(args.dumpbin, args.dll)
    current = {"count": len(names), "sha256": digest(names)}
    config = args.config.lower()
    library = args.library.lower()
    if args.update:
        try:
            data = json.loads(args.baseline.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            data = {}
        # Migrate the original core-only schema.
        if "debug" in data or "release" in data:
            data = {"loom": {key: data.pop(key)
                             for key in ("debug", "release")
                             if key in data}}
        data.setdefault(library, {})[config] = current
        args.baseline.write_text(
            json.dumps(data, indent=2, sort_keys=True) + "\n",
            encoding="utf-8")
        print(f"abi_exports: updated {args.baseline} [{library}/{config}] "
              f"({len(names)} symbols)")
        return 0

    try:
        data = json.loads(args.baseline.read_text(encoding="utf-8"))
        if "debug" in data or "release" in data:
            data = {"loom": {key: data.pop(key)
                             for key in ("debug", "release")
                             if key in data}}
        expected = data[library][config]
    except (OSError, json.JSONDecodeError, KeyError) as exc:
        print(f"abi_exports: cannot read baseline: {exc}", file=sys.stderr)
        return 2
    if expected.get("sha256") != current["sha256"] or \
            expected.get("count") != current["count"]:
        print(
            "abi_exports: exported symbol set changed\n"
            f"  expected {expected.get('count')} / {expected.get('sha256')}\n"
            f"  actual   {current['count']} / {current['sha256']}\n"
            "Review the dumpbin /exports diff and update "
            "test/abi/loom_exports.json with --update.",
            file=sys.stderr,
        )
        return 1
    print(f"abi_exports: {len(names)} symbols match baseline")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
