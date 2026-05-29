from dataclasses import dataclass, field
from typing import Dict, Iterable, List
import statistics
from collections import deque


from .hardware import ChannelSpec, TelemetryFrame


@dataclass
class ChannelStatus:
    channel: str
    value: float
    state: str
    reason: str


@dataclass
class MonitorResult:
    state: str
    channels: List[ChannelStatus] = field(default_factory=list)
    actions: List[str] = field(default_factory=list)


class RollingAnomalyDetector:
    def __init__(self, window_size: int = 25, threshold_sigma: float = 4.0) -> None:
        self.buffer = deque(maxlen=window_size)
        self.threshold_sigma = threshold_sigma

    def analyze(self, reading: float) -> bool:
        buffer_limit = self.buffer.maxlen
        if buffer_limit is not None and len(self.buffer) < buffer_limit:
            self.buffer.append(reading)
            return False
        
        mean = statistics.mean(self.buffer)
        stdev = statistics.stdev(self.buffer) if len(self.buffer) > 1 else 0.1
        stdev = max(stdev, 0.001)
        
        if abs(reading - mean) > (self.threshold_sigma * stdev):
            return True

        self.buffer.append(reading)
        return False


class HardwareMonitor:
    """Compatibility monitor for a single channel."""

    def __init__(self, window_size: int = 10, threshold_sigma: float = 3.0) -> None:
        self.detector = RollingAnomalyDetector(window_size, threshold_sigma)
        self.state = "NOMINAL"

    def analyze(self, reading: float) -> str:
        if len(self.detector.buffer) < (self.detector.buffer.maxlen or 0):
            self.detector.analyze(reading)
            return "INITIALIZING"

        self.state = "FAULT_DETECTED" if self.detector.analyze(reading) else "NOMINAL"
        return self.state


class HILMonitor:
    def __init__(
        self,
        specs: Iterable[ChannelSpec],
        actions_by_state: Dict[str, List[str]],
        window_size: int = 25,
        threshold_sigma: float = 4.0,
    ) -> None:
        self.specs = {spec.name: spec for spec in specs}
        self.actions_by_state = actions_by_state
        self.detectors = {
            name: RollingAnomalyDetector(window_size, threshold_sigma)
            for name in self.specs
        }

    def analyze(self, frame: TelemetryFrame) -> MonitorResult:
        channel_statuses: List[ChannelStatus] = []

        for channel, value in frame.items():
            spec = self.specs.get(channel)
            if spec is None:
                continue

            state, reason = self._threshold_state(spec, value)
            if state == "NOMINAL" and self.detectors[channel].analyze(value):
                state = "WARN"
                reason = "rolling statistical anomaly"
            elif state == "NOMINAL":
                reason = "within expected range"

            channel_statuses.append(ChannelStatus(channel, value, state, reason))

        aggregate = self._aggregate(channel_statuses)
        actions = self.actions_by_state.get(aggregate, [])
        return MonitorResult(aggregate, channel_statuses, actions)

    def _threshold_state(self, spec: ChannelSpec, value: float) -> tuple[str, str]:
        if spec.critical_min is not None and value < spec.critical_min:
            return "CRITICAL", f"below critical minimum {spec.critical_min:g} {spec.units}"
        if spec.critical_max is not None and value > spec.critical_max:
            return "CRITICAL", f"above critical maximum {spec.critical_max:g} {spec.units}"
        if spec.warning_min is not None and value < spec.warning_min:
            return "WARN", f"below warning minimum {spec.warning_min:g} {spec.units}"
        if spec.warning_max is not None and value > spec.warning_max:
            return "WARN", f"above warning maximum {spec.warning_max:g} {spec.units}"
        if value < spec.nominal_min or value > spec.nominal_max:
            return "WARN", f"outside nominal range {spec.nominal_min:g}-{spec.nominal_max:g} {spec.units}"
        return "NOMINAL", ""

    def _aggregate(self, statuses: Iterable[ChannelStatus]) -> str:
        states = {status.state for status in statuses}
        if "CRITICAL" in states:
            return "CRITICAL"
        if "WARN" in states:
            return "WARN"
        return "NOMINAL"
