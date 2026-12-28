"""Run rotating 80x24 probes on one X11 display. Use an idle, visible desktop."""
import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys

VERSIONS = ("baseline", "software", "hardware")
METRICS = {"startup": 1, "key": 20, "bulk": 2}


def parse(text):
    startup = re.findall(r"^startup_to_observed_frame_ms=([\d.]+) ready=1$", text, re.M)
    keys = re.findall(r"^frame_sample=(\d+) input_to_observed_frame_ms=([\d.]+) observed=1$", text, re.M)
    bulk = re.findall(r"^batch=(\d+) rows=10000 elapsed_ms=([\d.]+) read_ms=[\d.]+ observed=1$", text, re.M)
    if len(startup) != 1:
        raise ValueError("startup")
    result = {"startup": [float(startup[0])]}
    for name, rows in (("key", keys), ("bulk", bulk)):
        if [int(i) for i, _ in rows] != list(range(METRICS[name])):
            raise ValueError(name)
        result[name] = [float(value) for _, value in rows]
    return result


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in (*VERSIONS, "probe", "config", "out"):
        parser.add_argument("--" + name, required=True, type=Path)
    args = parser.parse_args()
    paths = {k: v.resolve(strict=True) for k, v in vars(args).items() if k != "out"}
    hashes = {k: digest(v) for k, v in paths.items()}
    if len({hashes[k] for k in VERSIONS}) != 3:
        parser.error("expected three distinct binaries")
    if not os.environ.get("DISPLAY") or os.environ.get("TERMOLE_TEST_GPU_FAULT"):
        parser.error("a live display without fault injection is required")
    out = args.out
    out.mkdir(parents=True, exist_ok=False)
    meta = {"sha256": hashes, "paths": {k: str(v) for k, v in paths.items()},
            "display": os.environ["DISPLAY"], "grid": [80, 24]}
    (out / "manifest.json").write_text(json.dumps(meta, indent=2))
    samples = {}
    failed = False
    with (out / "rounds.csv").open("w", newline="", buffering=1) as f:
        writer = csv.writer(f)
        writer.writerow(("group", "round", "version", "exit", "error"))
        for group in range(1, 4):
            for index in range(21):
                for step in range(3):
                    version = VERSIONS[(index + step) % 3]
                    path = out / f"{group}-{index}-{version}.log"
                    with path.open("wb") as log:
                        rc = subprocess.run([paths["probe"], paths[version], paths["config"],
                                             "--live-80x24"], stdout=log, stderr=subprocess.STDOUT).returncode
                    error = ""
                    try:
                        values = parse(path.read_text(errors="replace"))
                        if rc:
                            raise ValueError("exit")
                        if index:
                            for metric, times in values.items():
                                for bucket in (group, "combined"):
                                    samples.setdefault((bucket, version, metric), []).extend(times)
                    except ValueError as exc:
                        failed = True
                        error = str(exc)
                    writer.writerow((group, index, version, rc, error))
            print(f"group {group} finished", flush=True)
    if any(digest(v) != hashes[k] for k, v in paths.items()):
        raise RuntimeError("a benchmark input changed during the run")
    with (out / "p95.csv").open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(("group", "metric", "n", *VERSIONS, "limit", "pass"))
        for group in (1, 2, 3, "combined"):
            for metric, size in METRICS.items():
                n = (60 if group == "combined" else 20) * size
                values = [sorted(samples.get((group, v, metric), [])) for v in VERSIONS]
                if any(len(row) != n for row in values):
                    writer.writerow((group, metric, n, "", "", "", "", "incomplete"))
                    failed = True
                    continue
                p95 = [row[math.ceil(0.95*n)-1] for row in values]
                limit = round(p95[0]*1.2, 6)
                passed = max(p95[1:]) <= limit
                failed |= not passed
                writer.writerow((group, metric, n, *p95, limit, passed))
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
