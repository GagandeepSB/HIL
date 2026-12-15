import asyncio
from collections import deque
from contextlib import redirect_stdout
import io
import os
import csv
import math
from pathlib import Path
import random
import statistics
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import Mock

from main import run_profile
from src.hardware import HardwareBridge

from src.controller import RollingAnomalyDetector
from src.domains import profile_factory

MAIN = Path(__file__).resolve().parents[1] / "main.py"


class SimulatorTests(unittest.TestCase):
    def test_rolling_reference(self):
        rng = random.Random(17)
        for window in (1, 7, 30):
            detector = RollingAnomalyDetector(window, 4)
            reference = deque(maxlen=window)
            for i in range(1000):
                value = 80 + rng.uniform(-0.01, 0.01) + (1 if i % 61 == 55 else 0)
                anomaly = False
                if len(reference) == window:
                    deviation = statistics.stdev(reference) if window > 1 else 0.1
                    anomaly = abs(value - statistics.mean(reference)) > 4 * max(0.001, deviation)
                self.assertEqual(detector.analyze(value), anomaly)
                if not anomaly:
                    reference.append(value)
            self.assertEqual(detector.buffer, reference)

    def test_nonfinite(self):
        monitor = profile_factory("soc-gpu").monitor
        for value in (math.nan, math.inf, -math.inf):
            self.assertEqual(monitor.analyze({"vdd_gpu_v": value}).state, "CRITICAL")

    def test_replay(self):
        with tempfile.TemporaryDirectory() as directory:
            for profile, stop in [("soc-gpu", 135), ("automotive", 80)]:
                command = [sys.executable, MAIN, profile, "--fast"]
                path = Path(directory, "logs", f"{profile}_telemetry.csv")
                subprocess.run(command, cwd=directory, check=True, capture_output=True, timeout=5)
                data = path.read_bytes()
                path.unlink()
                subprocess.run(command, cwd=directory, check=True, capture_output=True, timeout=5)
                self.assertEqual(data, path.read_bytes())
                with path.open(newline="") as f:
                    rows = list(csv.DictReader(f))
                self.assertEqual(len(rows), stop + 1)
                self.assertEqual(float(rows[-1]["timestamp"]), stop / 100)
                self.assertEqual(rows[-1]["state"], "CRITICAL")
                rail = "vdd_gpu_v" if profile == "soc-gpu" else "battery_voltage_v"
                self.assertGreater(float(rows[-2][rail]), 0)
                self.assertEqual(float(rows[-1][rail]), 0)
                self.assertEqual(rows[-1]["actions"].split("|"),
                                 ["assert_gpu_reset", "disable_power_stage", "freeze_test_vector", "persist_crash_dump"]
                                 if profile == "soc-gpu" else
                                 ["open_safety_contactor", "command_zero_torque", "activate_fault_lamps",
                                  "persist_diagnostic_snapshot"])

    def test_bridge_outputs(self):
        cases = [
            ("soc-gpu", "vdd_gpu_v", {"fan_pwm_pct": 45, "gpu_reset_gpio": 1, "power_enable_gpio": 0}),
            ("automotive", "battery_voltage_v",
             {"safety_contactor": 0, "torque_command_nm": 0, "fault_lamp_gpio": 1}),
        ]
        for profile_name, rail, expected in cases:
            profile = profile_factory(profile_name)
            if profile_name == "automotive":
                profile.outputs["torque_command_nm"] = 80
            bridge = profile.hardware = Mock(spec=HardwareBridge)
            bridge.read_inputs.return_value = {rail: 0.0}
            with tempfile.TemporaryDirectory() as directory, redirect_stdout(io.StringIO()):
                previous = os.getcwd()
                try:
                    os.chdir(directory)
                    asyncio.run(run_profile(profile, 2, 1000))
                finally:
                    os.chdir(previous)
            bridge.read_inputs.assert_called_once()
            bridge.write_outputs.assert_called_once_with(expected)

    def test_fast_rejects_bridge(self):
        result = subprocess.run([sys.executable, MAIN, "--fast", "--raspberry-pi"], capture_output=True)
        self.assertEqual(result.returncode, 2)
