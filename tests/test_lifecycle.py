"""Software tests of the evidence validator using synthetic, independently specified inputs."""
from copy import deepcopy
import json
from pathlib import Path
import unittest

from src.lifecycle import CASES, template, unique, validate


ROOT = Path(__file__).resolve().parents[1]
PHASES = ("pre-silicon", "post-silicon", "platform")


def fixture(phase):
    return json.loads((ROOT / "examples/lifecycle" / (phase + ".json")).read_text(), object_pairs_hook=unique)


class LifecycleTests(unittest.TestCase):
    def test_all_domains(self):
        self.assertCountEqual(CASES, PHASES)
        scenarios = set()
        for phase in PHASES:
            capture = fixture(phase)
            self.assertEqual(len(capture["domains"]), 17)
            self.assertCountEqual(CASES[phase], capture["domains"])
            report = validate(phase, capture, fixture=True)
            self.assertEqual(report["status"], "fixture-pass", report)
            self.assertEqual(report["total"], 17)
            for domain, observed in capture["domains"].items():
                case = CASES[phase][domain]
                scenarios.add(case.scenario)
                # Use the independently authored example's fields. Each must be required.
                probes = [None] + [{k: v for k, v in observed.items() if k != key} for key in observed]
                probes += [dict(observed, **change) for change in (
                    {case.attempted: 0, case.completed: 0},
                    {case.completed: observed[case.completed] - 1},
                    {case.completed: observed[case.completed] + 1},
                    {case.errors: 1}, {case.errors: False}, {case.errors: -1},
                )]
                if case.metric:
                    probes += [dict(observed, **{case.metric: value})
                               for value in [case.low - 1, case.high + 1, float("nan"), True]]
                if case.sequence:
                    wrong = deepcopy(observed)
                    wrong["events"][0][0], wrong["events"][0][1] = wrong["events"][0][1], wrong["events"][0][0]
                    probes.extend([wrong, dict(observed, events=observed["events"][:-1])])
                for probe in probes:
                    with self.subTest(phase=phase, domain=domain, probe=probe):
                        bad = deepcopy(capture)
                        if probe is None:
                            del bad["domains"][domain]
                        else:
                            bad["domains"][domain] = probe
                        result = validate(phase, bad, fixture=True)
                        self.assertEqual(result["status"], "fixture-fail")
                        self.assertEqual(result["failed"], 1)
                        self.assertEqual([r["domain"] for r in result["results"] if r["errors"]], [domain])
        self.assertEqual(len(scenarios), 51)

    def test_specific_limits(self):
        # Independent boundary values prevent accidental relaxation of a plan.
        for phase, domain, key, good, bad in [
            ("pre-silicon", "concurrency", "active_masters", 2, 2.25),
            ("post-silicon", "hsio", "min_eye_margin_mv", 25, 24.99),
            ("post-silicon", "ras", "max_ras_interrupt_us", 400, 401),
            ("post-silicon", "fabric", "max_noc_latency_ns", 220, 221),
            ("platform", "cpu", "max_run_queue_ms", 10, 10.1),
            ("platform", "concurrency", "peak_simultaneous_agents", 3, 3.5),
            ("platform", "pnp", "sustained_perf_drop_pct", 12, 12.01),
        ]:
            capture = fixture(phase)
            for measurement, failures in [(good, 0), (bad, 1)]:
                capture["domains"][domain][key] = measurement
                self.assertEqual(validate(phase, capture, True)["failed"], failures, key)

    def test_trace_required(self):
        capture = fixture("pre-silicon")
        capture["source"] = "rtl"
        self.assertEqual(validate("pre-silicon", capture)["failed"], 1)
        self.assertEqual(validate("pre-silicon", capture, comparison={"retired": 17})["failed"], 1)
        self.assertEqual(validate("pre-silicon", capture, comparison={"retired": 16})["failed"], 0)

    def test_provenance_and_templates(self):
        for phase in PHASES:
            capture = fixture(phase)
            with self.assertRaises(ValueError):
                validate(phase, capture)
            other = "platform" if phase != "platform" else "pre-silicon"
            with self.assertRaises(ValueError):
                validate(other, capture, True)
            for bad in (dict(capture, target=""), dict(capture, run_id=" "),
                        dict(capture, source="board"), dict(capture, domains={"typo": {}})):
                with self.assertRaises(ValueError):
                    validate(phase, bad, True)
            blank = template(phase)
            blank.update(target="unit-test", run_id="empty")
            self.assertEqual(validate(phase, blank)["failed"], 17)
        with self.assertRaises(ValueError):
            json.loads('{"cpu":{}, "cpu":{}}', object_pairs_hook=unique)
