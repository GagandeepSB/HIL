"""Match individual observations against a separately supplied lab test plan."""
import argparse
import json
import math
from pathlib import Path

from src.lifecycle import CASES, SOURCES, unique

CONDITIONS = {
    "post-silicon": ("cold-start", "warm-start", "sustained-load", "recovery"),
    "platform": ("idle", "concurrent-load", "resume", "fault-recovery"),
}


def template(phase):
    operations = []
    for domain, case in CASES[phase].items():
        for condition in CONDITIONS[phase]:
            for index in range(max(case.minimum, 2)):
                operations.append(dict(id=f"{domain}/{condition}/{index}", scenario=case.scenario,
                                       stimulus="", expected="", budget_ns=None))
    return dict(phase=phase, target="", run_id="", operations=operations)


def label(value):
    return isinstance(value, str) and bool(value.strip())


def positive(value):
    return type(value) is int and value > 0


def index_rows(rows, fields):
    if not isinstance(rows, list):
        raise ValueError("expected a list of records")
    indexed = {}
    for row in rows:
        if not isinstance(row, dict) or set(row) != fields or not label(row["id"]):
            raise ValueError("invalid record fields or id")
        if row["id"] in indexed:
            raise ValueError("duplicate id " + row["id"])
        indexed[row["id"]] = row
    return indexed


def score(phase, plan, evidence, fixture=False):
    expected = template(phase)
    source = "fixture" if fixture else SOURCES[phase]
    if not isinstance(plan, dict) or plan.keys() != expected.keys() or plan["phase"] != phase:
        raise ValueError("wrong plan schema or phase")
    if not isinstance(evidence, dict) or set(evidence) != {"source", "target", "run_id", "phase", "observations"}:
        raise ValueError("wrong capture schema")
    if evidence["source"] != source or any(not label(plan[k]) or evidence[k] != plan[k]
                                           for k in ("phase", "target", "run_id")):
        raise ValueError("source or run identity mismatch")
    rows = index_rows(plan["operations"], set(expected["operations"][0]))
    actual = index_rows(evidence["observations"], {"id", "stimulus", "observed", "start_ns",
                                                  "end_ns", "errors", "events", "metric"})
    required = {r["id"]: r["scenario"] for r in expected["operations"]}
    if rows.keys() != required.keys() or actual.keys() != required.keys():
        raise ValueError("incomplete or unknown operation set")
    failures = {}
    for key, scenario in required.items():
        spec, obs = rows[key], actual[key]
        case = CASES[phase][key.split("/")[0]]
        if (spec["scenario"] != scenario or not positive(spec["budget_ns"])
                or not label(spec["stimulus"]) or not label(spec["expected"])):
            raise ValueError("unconfigured operation " + key)
        problems = []
        if obs["stimulus"] != spec["stimulus"] or obs["observed"] != spec["expected"]:
            problems.append("stimulus or result mismatch")
        start, end = obs["start_ns"], obs["end_ns"]
        if (type(start) is not int or start < 0 or not positive(end)
                or not 0 < end - start <= spec["budget_ns"]):
            problems.append("invalid timing or deadline exceeded")
        if type(obs["errors"]) is not int or obs["errors"] != 0:
            problems.append("error counter")
        if obs["events"] != list(case.sequence):
            problems.append("milestone order")
        metric = obs["metric"]
        if case.metric:
            if (type(metric) not in (int, float) or not case.low <= metric <= case.high
                    or not math.isfinite(metric)
                    or (case.metric == "peak_simultaneous_agents" and type(metric) is not int)):
                problems.append(case.metric)
        elif metric is not None:
            problems.append("unexpected metric")
        if problems:
            failures[key] = problems
    return dict(phase=phase, source=source, target=plan["target"], run_id=plan["run_id"],
                operations=len(rows), failures=failures, passed=not failures)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("phase", choices=CONDITIONS)
    parser.add_argument("--plan", type=Path)
    parser.add_argument("--capture", type=Path)
    parser.add_argument("--fixture", action="store_true")
    args = parser.parse_args()
    if not args.plan and not args.capture and not args.fixture:
        print(json.dumps(template(args.phase), indent=2))
        return 0
    if not args.plan or not args.capture:
        parser.error("provide both --plan and --capture")
    try:
        plan, capture = (json.loads(path.read_text(), object_pairs_hook=unique)
                         for path in (args.plan, args.capture))
        result = score(args.phase, plan, capture, args.fixture)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    print(json.dumps(result, indent=2))
    return int(not result["passed"])


if __name__ == "__main__":
    raise SystemExit(main())
