import csv
import json
import subprocess
import sys
import tempfile
from pathlib import Path


def run(cores, *args):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "results.csv"
        result = json.loads(subprocess.check_output([sys.argv[1], str(cores), "1000", path, *args]))
        with path.open(newline="") as trace:
            rows = list(csv.DictReader(trace))
    assert len(set(r["id"] for r in rows)) == len(rows) == result["offered"] - result["pending"]
    times = sorted(int(r["finished_ns"]) - int(r["issued_ns"]) for r in rows if r["status"] == "completed")
    assert len(times) == result["completed"] == len(rows) - result["failed"]
    assert (times[(99 * len(times) + 99) // 100 - 1] if times else None) == result["p99_ns"]
    return result


one = run(1)
many = run(16)
lost = run(16, "down")
assert one["offered"] == many["offered"] == lost["offered"]
assert 0 < one["completed"] < many["completed"]
assert one["failed"] > 0 == many["failed"]
assert lost["completed"] == 0 and lost["failed"] > 0
