"""Score paired terminal traces against a held-out suffix in issue order."""
import argparse
import csv
import json
import math
from pathlib import Path
from statistics import mean, median


def read_trace(path):
    rows = {}
    with Path(path).open(newline="", encoding="utf-8") as stream:
        reader = csv.DictReader(stream)
        if reader.fieldnames != ["id", "issued_ns", "finished_ns", "status"]:
            raise ValueError("expected hil-soc CSV header")
        for row in reader:
            if None in row or None in row.values():
                raise ValueError("ragged trace")
            key, start, finish = (int(row[k]) for k in reader.fieldnames[:3])
            if key in rows or min(key, start) < 0 or finish < start or finish >= 2**64:
                raise ValueError("duplicate ID or invalid timestamp")
            if row["status"] not in {"completed", "full", "lost", "uncorrectable", "poisoned"}:
                raise ValueError("unknown status")
            rows[key] = (start, finish - start, row["status"])
    return rows


def score(predicted, measured, expected, calibration=0):
    sim, ref = read_trace(predicted), read_trace(measured)
    if len(sim) != expected or sim.keys() != ref.keys() or not 0 <= calibration < expected:
        raise ValueError("incomplete traces or empty holdout")
    errors = []
    mismatch = 0
    for i, key in enumerate(sorted(sim, key=lambda k: (sim[k][0], k))):
        issued, latency, status = sim[key]
        actual_issue, actual, outcome = ref[key]
        if issued != actual_issue:
            raise ValueError("unaligned stimulus")
        mismatch += status != outcome
        if status == outcome == "completed":
            errors.append(latency - actual)
        elif i < calibration:
            raise ValueError("calibration requires completed pairs")
    bias = median(errors[:calibration]) if calibration else 0
    test = errors[calibration:]
    if not test:
        raise ValueError("no paired holdout completions")
    return dict(rows=expected, status_mismatches=mismatch, holdout_completions=len(test),
                fitted_bias_ns=bias, raw_mae_ns=mean(map(abs, test)),
                mae_ns=mean(abs(x - bias) for x in test),
                worst_ns=max(abs(x - bias) for x in test))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("predicted")
    parser.add_argument("measured")
    parser.add_argument("--expected", type=int, required=True)
    parser.add_argument("--calibration", type=int, default=0)
    parser.add_argument("--max-mae-ns", type=float, required=True)
    args = parser.parse_args()
    if not math.isfinite(args.max_mae_ns) or args.max_mae_ns < 0:
        parser.error("invalid error budget")
    try:
        report = score(args.predicted, args.measured, args.expected, args.calibration)
    except (ValueError, OSError, csv.Error) as error:
        parser.error(str(error))
    print(json.dumps(report, sort_keys=True))
    return int(bool(report["status_mismatches"]) or report["mae_ns"] > args.max_mae_ns)


if __name__ == "__main__":
    raise SystemExit(main())
