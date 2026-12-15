"""Exercise the shipped executables and phase validator together in a clean directory."""
import csv
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SIM, CPU = [Path(sys.argv.pop(1)).resolve() for _ in range(2)]
ROOT = Path(__file__).resolve().parents[2]
VALIDATOR = ROOT / "src/lifecycle.py"


class SystemTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def invoke(self, *args, code=0):
        p = subprocess.run(args, cwd=self.root, capture_output=True, text=True, timeout=15)
        self.assertEqual(p.returncode, code, p.stdout + p.stderr)
        return p.stdout

    def test_domain_plans(self):
        registry = json.loads(self.invoke(SIM, "soc-gpu", "--cpu", "--readiness-report"))
        names = [d["name"] for d in registry["domains"]]
        self.assertEqual(len(names), 17)
        for phase in ("pre-silicon", "post-silicon", "platform"):
            command = [sys.executable, VALIDATOR, phase]
            plan = json.loads(self.invoke(*command, "--plan"))
            self.assertCountEqual(names, plan)
            capture = ROOT / "examples/lifecycle" / (phase + ".json")
            self.invoke(*command, "--evidence", capture, code=1)
            report = json.loads(self.invoke(*command, "--fixture", "--evidence", capture))
            self.assertEqual(report["status"], "fixture-pass")
            self.assertCountEqual(names, [r["domain"] for r in report["results"]])
            blank = json.loads(self.invoke(*command, "--template"))
            blank.update(target="test", run_id="empty")
            path = self.root / "empty.json"
            path.write_text(json.dumps(blank))
            self.assertEqual(json.loads(self.invoke(*command, "--evidence", path, code=2))["failed"], 17)

    def test_trace_to_verification(self):
        # Compare with a hand-derived signature, then carry a real comparator
        # failure into the pre-silicon evidence report. Neither run involves RTL.
        program = ROOT / "examples/sum.hex"
        trace = self.invoke(CPU, program, "--pipeline", "interlocked")
        rows = list(csv.DictReader(trace.splitlines()))
        self.assertEqual((len(rows), rows[-2]["rd"], rows[-2]["result"], rows[-1]["trap"]),
                         (17, "3", "10", "breakpoint"))
        dut = self.root / "capture.csv"
        dut.write_text(trace)
        command = [sys.executable, VALIDATOR, "pre-silicon", "--fixture",
                   "--evidence", ROOT / "examples/lifecycle/pre-silicon.json",
                   "--cpu-runner", CPU, "--program", program, "--trace", dut]
        good = json.loads(self.invoke(*command))
        self.assertEqual(good["cpu_comparison"], {"retired": 16})
        self.assertEqual(good["status"], "fixture-pass")
        dut.write_text(trace.replace(",3,10,R,", ",3,11,R,"))
        report = json.loads(self.invoke(*command, code=2))
        self.assertIn("mismatch after 15 retired", report["cpu_comparison"]["error"])
        self.assertEqual([r["domain"] for r in report["results"] if r["errors"]], ["cpu"])

    def test_platform_replay(self):
        self.invoke(SIM, "soc-gpu", "--cpu", "--fast", "--no-stop", "--cycles", "401",
                    "--fail-on-critical", code=2)
        with (self.root / "logs/soc-gpu_cpp_telemetry.csv").open(newline="") as stream:
            rows = list(csv.DictReader(stream))
        self.assertEqual(len(rows), 401)
        self.assertGreater(float(rows[0]["cpu_retired_gips"]), 0)
        self.assertNotEqual(rows[179]["severity"], "CRITICAL")
        self.assertEqual(rows[180]["severity"], "CRITICAL")
        self.assertIn("assert-gpu-reset:gpu-gsp-firmware", rows[180]["actions"])
        self.assertTrue(rows[220]["network_summary"].startswith("tx=221/drop=1/"))
        self.assertGreaterEqual(float(rows[320]["dma_faults"]), 99)


if __name__ == "__main__":
    unittest.main()
