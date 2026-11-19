#!/usr/bin/env python3
"""Compare two binary PPM (P6) images with a per-channel tolerance."""

import argparse
import sys


def read_ppm(path):
    with open(path, "rb") as handle:
        data = handle.read()
    fields = []
    index = 0
    while len(fields) < 4 and index < len(data):
        while index < len(data) and data[index:index + 1].isspace():
            index += 1
        if data[index:index + 1] == b"#":
            while index < len(data) and data[index:index + 1] != b"\n":
                index += 1
            continue
        start = index
        while index < len(data) and not data[index:index + 1].isspace():
            index += 1
        fields.append(data[start:index])
    if len(fields) < 4 or fields[0] != b"P6":
        raise ValueError(f"{path}: expected a binary P6 PPM")
    width = int(fields[1])
    height = int(fields[2])
    max_value = int(fields[3])
    if max_value != 255:
        raise ValueError(f"{path}: only 8-bit PPM files are supported")
    index += 1
    pixels = data[index:index + width * height * 3]
    if len(pixels) != width * height * 3:
        raise ValueError(f"{path}: pixel data is truncated")
    return width, height, pixels


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("actual")
    parser.add_argument("reference")
    parser.add_argument("--tolerance", type=int, default=8,
                        help="maximum allowed per-channel difference")
    parser.add_argument("--max-diff-ratio", type=float, default=0.02,
                        help="maximum fraction of differing pixels")
    args = parser.parse_args()

    try:
        aw, ah, actual = read_ppm(args.actual)
        rw, rh, reference = read_ppm(args.reference)
    except (OSError, ValueError) as error:
        print(f"golden_image: {error}", file=sys.stderr)
        return 2

    if (aw, ah) != (rw, rh):
        print(f"golden_image: size mismatch {aw}x{ah} vs {rw}x{rh}",
              file=sys.stderr)
        return 1

    differing = 0
    max_delta = 0
    for index in range(0, len(actual), 3):
        pixel_differs = False
        for channel in range(3):
            delta = abs(actual[index + channel] - reference[index + channel])
            max_delta = max(max_delta, delta)
            if delta > args.tolerance:
                pixel_differs = True
        if pixel_differs:
            differing += 1

    total = aw * ah
    ratio = differing / total if total else 0.0
    print(f"golden_image: {aw}x{ah}, max delta {max_delta}, "
          f"{differing}/{total} pixels differ ({ratio:.3%})")
    if max_delta > args.tolerance or ratio > args.max_diff_ratio:
        print("golden_image: comparison failed", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
