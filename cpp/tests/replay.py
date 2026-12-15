"""End-to-end checks against the public CLI and telemetry contract."""
import csv
import json
import math
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

BINARY = Path(sys.argv.pop(1)).resolve()


class ReplayTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def invoke(self, *args, code=0):
        proc = subprocess.run([BINARY, *args], cwd=self.root, capture_output=True, text=True, timeout=15)
        self.assertEqual(proc.returncode, code, proc.stdout + proc.stderr)
        return proc.stdout

    def replay(self, profile, *args, code=0):
        path = self.root / f"{profile}_cpp_telemetry.csv"
        path.unlink(missing_ok=True)
        self.invoke(profile, "--fast", "--telemetry-dir", self.root, *args, code=code)
        with path.open(newline="") as f:
            return list(csv.DictReader(f))

    def test_catalog(self):
        expected = {
            "soc-gpu": {"llm-training": 4, "llm-inference": 3, "multimodal-rag": 3,
                        "graphics-ai-upscale": 3, "multi-tenant-ai": 4},
            "automotive": {"autonomous-perception": 4, "robotics-edge-ai": 3},
        }
        covered = set()
        for profile in ("soc-gpu", "automotive"):
            report = json.loads(self.invoke(profile, "--readiness-report"))
            self.assertEqual(report["profile"], profile)
            self.assertEqual(report["summary"]["workloads"], len(expected[profile]))
            self.assertEqual({w["key"]: w["phases"] for w in report["workloads"]}, expected[profile])
            domains = {
                "reset", "power-management", "memory", "fabric", "coherency", "concurrency",
                "hsio", "hiop", "ubox", "ras", "accelerator", "security", "pnp", "emulation", "telemetry"}
            if profile == "soc-gpu":
                domains.add("firmware")
            self.assertCountEqual([d["name"] for d in report["domains"]], domains)
            for workload in report["workloads"]:
                key = workload["key"]
                covered.add(key)
                with self.subTest(workload=key):
                    rows = self.replay(profile, "--workload", key, "--cycles", "901", "--hz", "10", "--no-stop")
                    self.assertEqual(len(rows), 901)
                    for i, row in enumerate(rows):
                        self.assertEqual(int(row["cycle"]), i)
                        self.assertEqual(float(row["time_s"]), i / 10)
                        self.assertGreater(float(row["workload_intensity"]), 0)
                        self.assertTrue(all(math.isfinite(float(v)) for k, v in row.items()
                                            if k not in ("actions", "severity", "network_summary")))
                    # Network summary order follows each profile's network declaration.
                    start, link, count = (220, 0, 5) if profile == "soc-gpu" else (230, 4, 6)
                    for cycle in (start - 1, start, start + 1, 900):
                        stats = rows[cycle]["network_summary"].split("|")
                        self.assertEqual(len(stats), count)
                        for index, item in enumerate(stats):
                            drops = cycle - start + 1 if index == link else 0
                            self.assertTrue(item.startswith(f"tx={cycle + 1}/drop={drops}/"), (index, item))
                    if profile == "soc-gpu":
                        self.assertGreaterEqual(float(rows[320]["dma_faults"]), 99)
                        if key == "llm-training":
                            self.assertGreater(float(rows[200]["nvlink_util_pct"]), 95)
                        if key == "graphics-ai-upscale":
                            self.assertGreater(float(rows[120]["frame_latency_ms"]), 24)
                    else:
                        self.assertEqual(rows[169]["steering_angle_deg"], rows[-1]["steering_angle_deg"])
                        if key == "autonomous-perception":
                            self.assertGreater(float(rows[330]["can_bus_load_pct"]), 100)
        self.assertEqual(covered, {line.split()[0] for line in self.invoke("--list-workloads").splitlines()})
        self.assertGreaterEqual(len(covered), 7)

    def test_stop_policy_and_replay(self):
        for profile, cycle, rail, action in [
            ("soc-gpu", 180, "vdd_gpu_v", "assert-gpu-reset"),
            ("automotive", 110, "battery_voltage_v", "command-zero-torque"),
        ]:
            rows = self.replay(profile, "--fail-on-critical", code=2)
            self.assertEqual(rows, self.replay(profile))
            self.assertEqual(len(rows), cycle + 1)
            self.assertEqual(float(rows[-1][rail]), 0)
            self.assertEqual(rows[-1]["severity"], "CRITICAL")
            self.assertIn(action, rows[-1]["actions"])
            self.assertEqual(rows[0]["workload_intensity"], "")
            self.assertIn("cycles=500", self.invoke(profile, "--fast", "--no-stop", "--no-csv",
                                                     "--fail-on-critical", code=2))
            self.assertFalse((self.root / "logs").exists())

    def test_fault_free(self):
        clean = self.replay("soc-gpu", "--no-faults", "--fail-on-critical")
        self.assertEqual(len(clean), 500)
        self.assertGreater(float(clean[-1]["vdd_gpu_v"]), 0.8)
        self.assertEqual(self.replay("soc-gpu", "--cycles", "0"), [])

    def test_cpu(self):
        report = json.loads(self.invoke("soc-gpu", "--cpu", "--readiness-report"))
        self.assertIn("cpu", {domain["name"] for domain in report["domains"]})
        args = ["--workload", "llm-training", "--cycles", "100", "--no-stop", "--cpu-cores"]
        small = self.replay("soc-gpu", *args, "1")[-1]
        large = self.replay("soc-gpu", *args, "16")[-1]
        self.assertGreater(float(small["cpu_backlog_ms"]), 50)
        self.assertEqual(small["severity"], "CRITICAL")
        self.assertEqual(float(large["cpu_backlog_ms"]), 0)
        self.assertGreater(float(large["cpu_retired_gips"]), float(small["cpu_retired_gips"]))

    def test_bad_input(self):
        for args in [("--cycles", "-1"), ("--hz", "nan"), ("--hz", "inf"), ("--hz", "0"),
                     ("--cpu-cores", "0"), ("--cpu-width", "17"), ("--cpu-ghz", "nan"),
                     ("automotive", "--cpu"), ("--unknown",), ("--workload",)]:
            self.invoke(*args, code=1)


if __name__ == "__main__":
    unittest.main()
