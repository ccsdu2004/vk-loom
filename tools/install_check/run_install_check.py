#!/usr/bin/env python3
"""Install Loom to a temporary prefix and build a minimal external consumer."""

import argparse
import os
import pathlib
import shutil
import subprocess
import sys


def run(command, *, cwd=None, env=None):
    print("+", " ".join(str(part) for part in command))
    result = subprocess.run(command, cwd=cwd, env=env)
    if result.returncode != 0:
        raise SystemExit(result.returncode)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", default="build")
    parser.add_argument("--config", default="Debug")
    parser.add_argument("--work-dir", default="")
    args = parser.parse_args()

    root = pathlib.Path(__file__).resolve().parents[2]
    build_dir = (root / args.build_dir).resolve()
    work_dir = (
        pathlib.Path(args.work_dir).resolve()
        if args.work_dir
        else pathlib.Path(os.environ.get("TEMP", root)) / "loom-install-check"
    )
    prefix = work_dir / "prefix"
    consumer_build = work_dir / "consumer-build"

    if work_dir.exists():
        shutil.rmtree(work_dir)
    work_dir.mkdir(parents=True, exist_ok=True)

    run(
        [
            "cmake",
            "--install",
            str(build_dir),
            "--config",
            args.config,
            "--prefix",
            str(prefix),
        ],
        cwd=root,
    )
    run(
        [
            "cmake",
            "-S",
            str(root / "tools/install_check/consumer"),
            "-B",
            str(consumer_build),
            f"-DCMAKE_PREFIX_PATH={prefix}",
            "-DCMAKE_BUILD_TYPE=Debug",
        ],
        cwd=root,
    )
    run(
        [
            "cmake",
            "--build",
            str(consumer_build),
            "--config",
            args.config,
        ],
        cwd=root,
    )

    executable = consumer_build / args.config / "loom_install_consumer.exe"
    if not executable.exists():
        executable = consumer_build / "loom_install_consumer"
    env = os.environ.copy()
    env["PATH"] = str(prefix / "bin") + os.pathsep + env.get("PATH", "")
    run([str(executable)], cwd=work_dir, env=env)
    print(f"install_check: passed ({prefix})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
