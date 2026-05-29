from dataclasses import dataclass
from typing import Dict, List

from .controller import HILMonitor
from .hardware import ChannelSpec, HardwareBridge, NullHardwareBridge, RaspberryPiBridge, SensorInterface
from .sensors import automotive_sensors, soc_gpu_sensors


@dataclass(frozen=True)
class FaultEvent:
    cycle: int
    channel: str
    mode: str


@dataclass
class HILProfile:
    key: str
    name: str
    description: str
    sensors: List[SensorInterface]
    specs: List[ChannelSpec]
    monitor: HILMonitor
    fault_schedule: List[FaultEvent]
    outputs: Dict[str, float]
    hardware: HardwareBridge


def build_soc_gpu_hil(use_raspberry_pi: bool = False) -> HILProfile:
    specs = [
        ChannelSpec("gpu_core_temp_c", "degC", 35, 82, warning_max=88, critical_max=95),
        ChannelSpec("soc_junction_temp_c", "degC", 32, 78, warning_max=85, critical_max=92),
        ChannelSpec("vdd_gpu_v", "V", 0.84, 0.98, warning_min=0.80, warning_max=1.03, critical_min=0.74, critical_max=1.08),
        ChannelSpec("vdd_soc_v", "V", 0.92, 1.04, warning_min=0.88, warning_max=1.08, critical_min=0.82, critical_max=1.12),
        ChannelSpec("gpu_power_w", "W", 55, 255, warning_max=285, critical_max=325),
        ChannelSpec("frame_latency_ms", "ms", 4, 18, warning_max=25, critical_max=40),
        ChannelSpec("pcie_link_errors", "count", 0, 1, warning_max=3, critical_max=10),
    ]
    actions = {
        "WARN": ["raise_thermal_fan_curve", "capture_trace_window", "notify_test_operator"],
        "CRITICAL": ["assert_gpu_reset", "disable_power_stage", "freeze_test_vector", "persist_crash_dump"],
    }
    return HILProfile(
        key="soc-gpu",
        name="SoC and GPU HIL",
        description="Thermal, power, performance, and interconnect supervision for silicon validation benches.",
        sensors=soc_gpu_sensors(),
        specs=specs,
        monitor=HILMonitor(specs, actions, window_size=30, threshold_sigma=4.2),
        fault_schedule=[
            FaultEvent(90, "frame_latency_ms", "spike"),
            FaultEvent(135, "vdd_gpu_v", "dropout"),
            FaultEvent(165, "gpu_core_temp_c", "drift"),
        ],
        outputs={"fan_pwm_pct": 45.0, "gpu_reset_gpio": 0.0, "power_enable_gpio": 1.0},
        hardware=_hardware(use_raspberry_pi),
    )


def build_automotive_hil(use_raspberry_pi: bool = False) -> HILProfile:
    specs = [
        ChannelSpec("vehicle_speed_kph", "kph", 0, 130, warning_max=150, critical_max=180),
        ChannelSpec("steering_angle_deg", "deg", -35, 35, warning_min=-55, warning_max=55, critical_min=-75, critical_max=75),
        ChannelSpec("brake_pressure_bar", "bar", 0, 60, warning_max=90, critical_max=120),
        ChannelSpec("battery_voltage_v", "V", 12.2, 14.8, warning_min=11.7, warning_max=15.2, critical_min=10.8, critical_max=16.0),
        ChannelSpec("imu_yaw_rate_dps", "deg/s", -18, 18, warning_min=-30, warning_max=30, critical_min=-45, critical_max=45),
        ChannelSpec("motor_torque_nm", "Nm", -80, 260, warning_min=-130, warning_max=320, critical_min=-180, critical_max=400),
        ChannelSpec("can_bus_load_pct", "%", 0, 70, warning_max=85, critical_max=95),
    ]
    actions = {
        "WARN": ["degrade_assist_level", "mark_can_trace", "request_driver_takeover"],
        "CRITICAL": ["open_safety_contactor", "command_zero_torque", "activate_fault_lamps", "persist_diagnostic_snapshot"],
    }
    return HILProfile(
        key="automotive",
        name="Automotive Vehicle HIL",
        description="Vehicle dynamics, powertrain, braking, low-voltage, and CAN-bus supervision for ECU validation.",
        sensors=automotive_sensors(),
        specs=specs,
        monitor=HILMonitor(specs, actions, window_size=30, threshold_sigma=4.0),
        fault_schedule=[
            FaultEvent(80, "battery_voltage_v", "dropout"),
            FaultEvent(120, "steering_angle_deg", "stuck"),
            FaultEvent(155, "can_bus_load_pct", "spike"),
        ],
        outputs={"safety_contactor": 1.0, "torque_command_nm": 0.0, "fault_lamp_gpio": 0.0},
        hardware=_hardware(use_raspberry_pi),
    )


def profile_factory(key: str, use_raspberry_pi: bool = False) -> HILProfile:
    if key == "soc-gpu":
        return build_soc_gpu_hil(use_raspberry_pi)
    if key == "automotive":
        return build_automotive_hil(use_raspberry_pi)
    raise ValueError(f"Unknown HIL profile: {key}")


def available_profiles() -> list[str]:
    return ["soc-gpu", "automotive"]


def _hardware(use_raspberry_pi: bool) -> HardwareBridge:
    return RaspberryPiBridge() if use_raspberry_pi else NullHardwareBridge()
