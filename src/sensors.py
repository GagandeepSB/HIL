import math
import random
from dataclasses import dataclass
from typing import Callable, Optional

from .hardware import SensorInterface


SignalFn = Callable[[float], float]


@dataclass
class NoiseModel:
    amplitude: float = 0.0
    seed: int = 7

    def __post_init__(self) -> None:
        self._rng = random.Random(self.seed)

    def sample(self) -> float:
        if self.amplitude <= 0:
            return 0.0
        return self._rng.uniform(-self.amplitude, self.amplitude)


class SignalSensor(SensorInterface):
    """Sensor backed by a deterministic waveform and optional fault injection."""

    def __init__(
        self,
        name: str,
        units: str,
        signal: SignalFn,
        noise: Optional[NoiseModel] = None,
    ) -> None:
        self.name = name
        self.units = units
        self.signal = signal
        self.noise = noise or NoiseModel()
        self.fault_mode: Optional[str] = None
        self.last_val = 0.0

    def read(self, elapsed_s: float) -> float:
        val = self.signal(elapsed_s) + self.noise.sample()

        if self.fault_mode == "stuck":
            return self.last_val
        if self.fault_mode == "spike":
            val *= 1.45
        if self.fault_mode == "dropout":
            val = 0.0
        if self.fault_mode == "drift":
            val += elapsed_s * 0.18

        self.last_val = val
        return val

    def inject_fault(self, mode: str) -> None:
        self.fault_mode = mode


class ThermalSensor(SignalSensor):
    def __init__(self) -> None:
        super().__init__(
            name="thermal_c",
            units="degC",
            signal=lambda t: 25.0 + (5.0 * math.sin(t)),
            noise=NoiseModel(amplitude=0.08),
        )


def soc_gpu_sensors() -> list[SignalSensor]:
    return [
        SignalSensor(
            "gpu_core_temp_c",
            "degC",
            lambda t: 48.0 + 21.0 * _load_curve(t) + 2.2 * math.sin(t / 3.5),
            NoiseModel(0.15, seed=11),
        ),
        SignalSensor(
            "soc_junction_temp_c",
            "degC",
            lambda t: 44.0 + 16.0 * _load_curve(t + 2.0) + 1.5 * math.sin(t / 4.0),
            NoiseModel(0.12, seed=12),
        ),
        SignalSensor(
            "vdd_gpu_v",
            "V",
            lambda t: 0.91 + 0.045 * math.sin(t / 2.0) - 0.015 * _load_curve(t),
            NoiseModel(0.004, seed=13),
        ),
        SignalSensor(
            "vdd_soc_v",
            "V",
            lambda t: 0.98 + 0.025 * math.sin(t / 2.8),
            NoiseModel(0.003, seed=14),
        ),
        SignalSensor(
            "gpu_power_w",
            "W",
            lambda t: 95.0 + 145.0 * _load_curve(t) + 14.0 * math.sin(t / 1.7),
            NoiseModel(0.8, seed=15),
        ),
        SignalSensor(
            "frame_latency_ms",
            "ms",
            lambda t: 8.0 + 5.5 * _load_curve(t - 4.0) + 0.9 * math.sin(t / 1.3),
            NoiseModel(0.12, seed=16),
        ),
        SignalSensor(
            "pcie_link_errors",
            "count",
            lambda t: 0.0 if int(t) % 37 else 1.0,
            NoiseModel(0.0, seed=17),
        ),
    ]


def automotive_sensors() -> list[SignalSensor]:
    return [
        SignalSensor(
            "vehicle_speed_kph",
            "kph",
            lambda t: max(0.0, 72.0 + 22.0 * math.sin(t / 8.0) - 14.0 * math.sin(t / 21.0)),
            NoiseModel(0.25, seed=21),
        ),
        SignalSensor(
            "steering_angle_deg",
            "deg",
            lambda t: 12.0 * math.sin(t / 3.0) + 3.0 * math.sin(t / 0.9),
            NoiseModel(0.1, seed=22),
        ),
        SignalSensor(
            "brake_pressure_bar",
            "bar",
            lambda t: max(0.0, 6.0 * math.sin(t / 5.0) + 32.0 * _pulse(t, period=19.0, width=2.5)),
            NoiseModel(0.18, seed=23),
        ),
        SignalSensor(
            "battery_voltage_v",
            "V",
            lambda t: 13.6 - 0.35 * _pulse(t, period=17.0, width=4.0) + 0.08 * math.sin(t / 6.0),
            NoiseModel(0.015, seed=24),
        ),
        SignalSensor(
            "imu_yaw_rate_dps",
            "deg/s",
            lambda t: 4.8 * math.sin(t / 2.6) + 1.4 * math.sin(t / 0.7),
            NoiseModel(0.08, seed=25),
        ),
        SignalSensor(
            "motor_torque_nm",
            "Nm",
            lambda t: 115.0 + 80.0 * _load_curve(t / 1.4) - 95.0 * _pulse(t, period=19.0, width=2.5),
            NoiseModel(0.9, seed=26),
        ),
        SignalSensor(
            "can_bus_load_pct",
            "%",
            lambda t: 32.0 + 23.0 * _load_curve(t + 3.0) + 5.0 * math.sin(t / 2.0),
            NoiseModel(0.4, seed=27),
        ),
    ]


def _load_curve(t: float) -> float:
    return 0.5 + 0.5 * math.sin(t / 6.0)


def _pulse(t: float, period: float, width: float) -> float:
    return 1.0 if t % period < width else 0.0
