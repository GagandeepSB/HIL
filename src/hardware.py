from abc import ABC, abstractmethod
from dataclasses import dataclass
from typing import Dict, Iterable, Optional


TelemetryFrame = Dict[str, float]


@dataclass(frozen=True)
class ChannelSpec:
    """Runtime contract for one HIL telemetry channel."""

    name: str
    units: str
    nominal_min: float
    nominal_max: float
    warning_min: Optional[float] = None
    warning_max: Optional[float] = None
    critical_min: Optional[float] = None
    critical_max: Optional[float] = None


class SensorInterface(ABC):
    """Hardware Abstraction Layer for simulated or physical sensor sources."""

    name: str
    units: str

    @abstractmethod
    def read(self, elapsed_s: float) -> float:
        """Fetch telemetry from the device at the current simulation time."""

    @abstractmethod
    def inject_fault(self, mode: str) -> None:
        """Inject deterministic anomalies into the hardware stream."""


class HardwareBridge(ABC):
    """Optional physical I/O bridge for benches backed by Raspberry Pi hardware."""

    @abstractmethod
    def read_inputs(self, channels: Iterable[str]) -> TelemetryFrame:
        """Read physical channels that should override simulated telemetry."""

    @abstractmethod
    def write_outputs(self, outputs: TelemetryFrame) -> None:
        """Drive physical outputs such as GPIO, PWM, DACs, or CAN adapters."""


class NullHardwareBridge(HardwareBridge):
    """No-op bridge used when the simulator runs without attached hardware."""

    def read_inputs(self, channels: Iterable[str]) -> TelemetryFrame:
        return {}

    def write_outputs(self, outputs: TelemetryFrame) -> None:
        return None


class RaspberryPiBridge(HardwareBridge):
    """
    Raspberry Pi bridge placeholder with graceful simulation fallback.

    The class intentionally avoids importing Pi-only libraries at module import
    time so this project remains runnable on a workstation. Wire in gpiozero,
    smbus2, python-can, or spidev here when the bench has real HIL fixtures.
    """

    def __init__(self) -> None:
        self.available = self._detect_pi_runtime()

    def _detect_pi_runtime(self) -> bool:
        try:
            import gpiozero  # type: ignore  # noqa: F401
        except Exception:
            return False
        return True

    def read_inputs(self, channels: Iterable[str]) -> TelemetryFrame:
        if not self.available:
            return {}
        # Hook ADC, I2C, SPI, or CAN reads here for real bench signals.
        return {}

    def write_outputs(self, outputs: TelemetryFrame) -> None:
        if not self.available:
            return None
        # Hook GPIO/PWM/DAC/CAN writes here for stimulus and fault relays.
        return None
