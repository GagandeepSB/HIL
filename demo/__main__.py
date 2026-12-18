"""Generate a self-contained report with live benchmark and fixture decisions."""
import argparse
import base64
import json
from pathlib import Path

from src.lifecycle import CASES, evaluate, validate, unique
from tools.demo_benchmark import benchmark

HERE = Path(__file__).resolve().parent


def examples():
    result = {}
    for phase, cases in CASES.items():
        path = HERE.parent / "examples" / "lifecycle" / (phase + ".json")
        capture = json.loads(path.read_text(), object_pairs_hook=unique)
        if validate(phase, capture, fixture=True)["failed"]:
            raise ValueError(f"broken baseline in {phase}")
        for name, case in cases.items():
            sample = capture["domains"][name]
            failed = {**sample, case.errors: 1}
            errors = evaluate(case, failed)
            if errors != [f"{case.errors} must be zero"]:
                raise ValueError(f"unexpected injection outcome in {phase}/{name}")
            result.setdefault(name, []).append(dict(
                phase=phase, scenario=case.scenario, sample=sample, changed=failed,
                reason=errors[0], attempted=case.attempted, completed=case.completed,
                errors=case.errors, metric=case.metric, limits=[case.low, case.high]))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--out", type=Path, default=Path("build/explorer.html"))
    args = parser.parse_args()
    report = dict(cases=examples(), benchmark=benchmark(args.binary, 5))
    template = (HERE / "explorer.html.in").read_text(encoding="utf-8")
    data = json.dumps(report).replace("<", r"\u003c")
    cover = base64.b64encode((HERE / "signals.svg").read_bytes()).decode()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(template.replace("@IMAGE@", cover).replace("@DATA@", data), encoding="utf-8")
    print(args.out.resolve().as_uri())


if __name__ == "__main__":
    main()
