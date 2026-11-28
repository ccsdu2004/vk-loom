#!/usr/bin/env python3
"""Fail when samples hand-roll basic primitive geometry.

The rule is intentionally narrow: cube/sphere/plane primitives must come from
loom-geometry. Fullscreen quads, text glyph meshes and imported/procedural
terrain data are outside this check.
"""

import argparse
import re
import sys
from pathlib import Path

PATTERNS = (
    re.compile(r"\bMeshData\s+make(?:Cube|Sphere|Plane)\s*\("),
)

ALLOW = {
    # Existing non-primitive helpers: text glyph batch and fullscreen quad.
    "samples/showcase/Main.cpp",
    "samples/text_demo/Main.cpp",
    "samples/texture_demo/Main.cpp",
    "samples/subpass_demo/Main.cpp",
    "samples/texel_buffer/Main.cpp",
}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, default=Path.cwd())
    args = parser.parse_args()
    root = args.root.resolve()
    failures = []
    for path in sorted((root / "samples").rglob("*.cpp")):
        rel = path.relative_to(root).as_posix()
        if rel in ALLOW:
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for pattern in PATTERNS:
            for match in pattern.finditer(text):
                line = text.count("\n", 0, match.start()) + 1
                failures.append(f"{rel}:{line}: {match.group(0).strip()}")
    if failures:
        print("sample geometry policy violations:", file=sys.stderr)
        for failure in failures:
            print(f"  {failure}", file=sys.stderr)
        return 1
    print("sample geometry policy: ok")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
