"""Summarize one traced terminal process and optionally its T21 probe log."""
import argparse
import csv
import math
import re
from collections import defaultdict
from pathlib import Path


def summarize(path, probe=None):
    with path.open(newline="", encoding="ascii") as stream:
        records = list(csv.DictReader(stream))
    if not records or records[-1]["stage"] != "dropped" or int(records.pop()["amount"]):
        raise ValueError("missing trace footer or dropped records")
    samples = defaultdict(list)
    totals = defaultdict(int)
    parsed = {}
    submits = []
    # Output notifications may coalesce. Match the newest revision actually
    # included in a snapshot, never pair by array index.
    for record in records:
        stage = record["stage"]
        start, end, amount = (int(record[k]) for k in ("start_100ns", "end_100ns", "amount"))
        key = int(record["session"]), int(record["revision"])
        if start > end or start <= 0:
            raise ValueError(f"invalid clock range in {stage}")
        samples[stage].append(end - start)
        totals[stage] += amount
        if stage == "vt":
            parsed[key] = end
        elif stage == "snapshot" and key in parsed:
            samples["vt_to_snapshot_start"].append(start - parsed.pop(key))
        # Large XPutImage calls stream multiple requests. The first rows can
        # be visible before XPutImage returns and before the explicit XFlush.
        elif stage in ("present", "present1", "glswap", "glcopy", "xput", "gdi"):
            if not stage.startswith("present") or amount == 0:
                submits.append((start, end, key))
    if not submits or not all(samples[k] for k in ("vt", "snapshot", "compose")):
        raise ValueError("incomplete pipeline")
    if probe:
        observations = re.findall(
            r"observation=(\d+) start_100ns=(\d+) end_100ns=(\d+) ok=(\d+)",
            probe.read_text(encoding="utf-8", errors="replace"))
        if [int(row[0]) for row in observations] != list(range(23)):
            raise ValueError("expected startup, 20 keys and two 10,000-line batches")
        for index, begin, end, ok in observations:
            begin, end = int(begin), int(end)
            if ok != "1" or end <= begin:
                raise ValueError(f"missing observation {index}")
            candidates = [(start, stamp, key) for start, stamp, key in submits
                          if begin <= start <= end]
            if not candidates:
                raise ValueError(f"no submission for observation {index}")
            # More than one frame may have been submitted during the probe.
            # Keep all candidates, without claiming which the compositor used.
            print(f"observation={index} submissions={candidates} visible_by={end}")
            name = "startup" if index == "0" else "key" if int(index) <= 20 else "bulk"
            samples[name].append(end - begin)
    for name, times in sorted(samples.items()):
        if name in ("ink_hits", "ink_misses", "mask_loads"):
            print(f"{name} frames={len(times)} total={totals[name]}")
            continue
        times.sort()
        if times[0] < 0:
            raise ValueError(f"nonmonotonic {name}")
        p50, p95 = (times[math.ceil(len(times) * p) - 1] / 10000 for p in (.5, .95))
        size = f" bytes={totals[name]}" if name in ("vt", "atlas", "upload", "xput", "gdi") else ""
        print(f"{name} n={len(times)} p50_ms={p50:.4f} p95_ms={p95:.4f}{size}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--probe", type=Path)
    args = parser.parse_args()
    summarize(args.trace, args.probe)
