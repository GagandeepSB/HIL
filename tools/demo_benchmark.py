"""Run fixed-demand SoC experiments and verify the CSV before reporting results."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import statistics
import subprocess
import tempfile
import time


def verify(path, summary, down):
    ids = set()
    delays = []
    with path.open(newline="") as stream:
        for row in csv.DictReader(stream):
            key, start, end = (int(row[k]) for k in ("id", "issued_ns", "finished_ns"))
            if key in ids or not 0 <= key < summary["offered"] or not 0 <= start <= end <= 10**9:
                raise ValueError("duplicate, unknown or out-of-window response")
            ids.add(key)
            if row["status"] == "completed" and not down:
                delays.append(end-start)
            elif row["status"] != ("lost" if down else "full"):
                raise ValueError("unexpected response status")
    delays.sort()
    p99 = delays[(99*len(delays)-1)//100] if delays else None
    if (summary["completed"] != len(delays) or summary["failed"] != len(ids)-len(delays)
            or summary["pending"] != summary["offered"]-len(ids) or summary["p99_ns"] != p99
            or not ids or (not down and not delays)):
        raise ValueError("trace and summary disagree")
    return hashlib.sha256(path.read_bytes()).hexdigest()


def benchmark(binary, repeats):
    runs = []
    with tempfile.TemporaryDirectory() as root:
        trace = Path(root) / "terminal.csv"
        for cores, down in [(1, False), (2, False), (4, False), (16, False), (16, True)]:
            samples = []
            command = [binary.resolve(), str(cores), "1000", trace] + (["down"] if down else [])
            for trial in range(repeats+1):
                trace.unlink(missing_ok=True)
                start = time.perf_counter_ns()
                raw = subprocess.check_output(command, text=True, timeout=60)
                elapsed = time.perf_counter_ns() - start
                summary = json.loads(raw)
                digest = verify(trace, summary, down)
                if trial == 0:
                    reference = summary, digest
                elif reference != (summary, digest):
                    raise ValueError("non-deterministic replay")
                else:
                    samples.append(elapsed)
            runs.append(dict(cores=cores, link="down" if down else "up", **summary,
                             median_host_ns=statistics.median(samples), samples_ns=samples, sha256=digest))
    completed = {r["cores"]: r["completed"] for r in runs if r["link"] == "up"}
    if len({r["offered"] for r in runs}) != 1 or completed[1] >= completed[16]:
        raise ValueError("demand or core scaling invariant failed")
    return dict(simulated_ms=1000, workload="llm-inference", runs=runs)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--repeats", type=int, default=5)
    args = parser.parse_args()
    if args.repeats < 1:
        parser.error("repeats must be positive")
    print(json.dumps(benchmark(args.binary, args.repeats), indent=2))
