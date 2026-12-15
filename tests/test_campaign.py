import unittest

from src.campaign import CONDITIONS, score, template
from src.lifecycle import CASES


def inputs(phase):
    plan = template(phase)
    plan.update(target="fixture-only", run_id="trial")
    data = dict(phase=phase, target=plan["target"], run_id="trial", source="fixture", observations=[])
    for row in plan["operations"]:
        key = row["id"]
        case = CASES[phase][key.split("/")[0]]
        row.update(stimulus="input-" + key, expected="reply-" + key, budget_ns=100)
        data["observations"].append(dict(id=key, stimulus=row["stimulus"], observed=row["expected"],
                                         errors=0, start_ns=5, end_ns=105, events=list(case.sequence),
                                         metric=case.high if case.metric else None))
    return plan, data


class Campaign(unittest.TestCase):
    def test_every_domain_and_condition(self):
        for phase in CONDITIONS:
            plan, data = inputs(phase)
            self.assertTrue(score(phase, plan, data, True)["passed"])
            for domain in CASES[phase]:
                for condition in CONDITIONS[phase]:
                    key = f"{domain}/{condition}/0"
                    row = next(r for r in data["observations"] if r["id"] == key)
                    with self.subTest(key=key, phase=phase):
                        original = row.copy()
                        row.update(observed="wrong", end_ns=106, errors=1, events=["unexpected"], metric=-1)
                        result = score(phase, plan, data, True)
                        self.assertEqual(set(result["failures"]), {key})
                        self.assertEqual(len(result["failures"][key]), 5)
                        row.update(original)

    def test_reject_bad_evidence(self):
        for phase in CONDITIONS:
            plan, data = inputs(phase)
            with self.assertRaises(ValueError):
                score(phase, plan, data)
            for field in ("target", "run_id", "phase", "source"):
                with self.assertRaises(ValueError):
                    score(phase, plan, {**data, field: "wrong"}, True)
            rows = data["observations"]
            for invalid in (rows[1:], rows + rows[:1], [*rows[1:], {**rows[0], "id": "unknown"}]):
                with self.assertRaises(ValueError):
                    score(phase, plan, {**data, "observations": invalid}, True)

    def test_platform_single_faults(self):
        plan, data = inputs("platform")
        self.assertEqual(len(plan["operations"]), 172)
        for domain, field, invalid in (
            ("cpu", "end_ns", 106), ("cpu", "start_ns", 105),
            ("memory", "metric", 19.9), ("concurrency", "metric", 3.5),
            ("firmware", "events", ["update", "reject", "ready", "rollback"]),
            ("hsio", "stimulus", "wrong-device"), ("fabric", "errors", 1),
            ("telemetry", "observed", "missing-bundle"),
        ):
            key = f"{domain}/resume/0"
            row = next(r for r in data["observations"] if r["id"] == key)
            old = row[field]
            row[field] = invalid
            self.assertEqual(set(score("platform", plan, data, True)["failures"]), {key})
            row[field] = old
