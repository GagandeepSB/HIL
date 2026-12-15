"""Run in the gcov output directory after gcov -b."""
import json
from pathlib import Path
import re


def coverage(name):
    lines = Path(name + ".cpp.gcov").read_text().splitlines()
    counters = [line.split(":", 1)[0].strip() for line in lines if ":" in line]
    hits = sum(bool(re.fullmatch(r"[1-9][0-9]*[*]?", counter)) for counter in counters)
    total = hits + sum(counter in ("#####", "=====") for counter in counters)
    branches = [line for line in lines if line.startswith("branch ")]
    taken = sum(bool(re.search(r"taken [1-9]", line)) for line in branches)
    if not total or not branches:
        raise ValueError(f"Missing coverage for {name}")
    return dict(lines_hit=hits, lines=total, line_pct=100 * hits / total,
                branches_taken=taken, branches=len(branches), branch_pct=100 * taken / len(branches))


report = {name: coverage(name) for name in ("cpu", "rv32")}
text = json.dumps(report, indent=2)
Path("cpu-coverage.json").write_text(text + "\n")
print(text)
# Leave headroom for differences in GCC's generated code for STL operations.
if report["cpu"]["line_pct"] < 90 or report["rv32"]["line_pct"] < 95 or report["rv32"]["branch_pct"] < 85:
    raise SystemExit("CPU coverage below minimum")
