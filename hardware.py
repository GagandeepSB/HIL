from abc import ABC, abstractmethod

class SensorInterface(ABC):
    """
    Hardware Abstraction Layer (HAL).
    Defines the mandatory protocol for all simulated industrial devices.
    """
    @abstractmethod
    def read(self) -> float:
        """Fetch high-precision telemetry from the simulated device."""
        pass

    @abstractmethod
    def inject_fault(self, mode: str) -> None:
        """Inject deterministic anomalies into the hardware stream."""
        pass