#!/usr/bin/env python3
"""Compare executables from bench/r7rs.sh --aot with the load-time compiler."""
import argparse
import csv
from pathlib import Path
import statistics
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "out/bench"
SUITE = ROOT / "out/r7rs-benchmarks"


def measure(command, name):
    with (SUITE / "inputs" / (name + ".input")).open("rb") as data:
        start = time.perf_counter()
        output = subprocess.check_output(command, cwd=SUITE, stdin=data, timeout=120)
        wall = time.perf_counter() - start
    marker = b"+!CSVLINE!+"
    if marker not in output:
        raise RuntimeError(f"{name} failed to report a valid result: {output[-500:]!r}")
    label, seconds = output.rsplit(marker, 1)[1].splitlines()[0].rsplit(b",", 1)
    return label, float(seconds), wall


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("names", nargs="+", help="benchmark names, e.g. fib fft compiler")
    parser.add_argument("--runs", type=int, default=3, help="fresh processes per mode")
    args = parser.parse_args()
    if args.runs < 1:
        parser.error("--runs must be positive")
    writer = csv.writer(sys.stdout)
    writer.writerow(["name", "load_kernel_s", "aot_kernel_s", "load_wall_s", "aot_wall_s"])
    for index, name in enumerate(args.names):
        executable = OUT / (name + "-aot")
        source = OUT / (name + "-aot.scm")
        if not executable.is_file() or not source.is_file():
            parser.error(f"first run bench/r7rs.sh --aot {name}")
        commands = [[ROOT / "build/scheme", "-O2", source], [executable]]
        results = [[], []]
        for run in range(args.runs):
            first = (index + run) % 2
            for mode in (first, 1 - first):
                results[mode].append(measure(commands[mode], name))
        if len({r[0] for group in results for r in group}) != 1:
            raise RuntimeError(f"{name} reported inconsistent workloads")
        writer.writerow([name] + [
            round(statistics.median(row[field] for row in group), 6)
            for field in (1, 2) for group in results
        ])
        sys.stdout.flush()


if __name__ == "__main__":
    main()
