from hardware import SensorInterface
import math
import time

class ThermalSensor(SensorInterface):
    def __init__(self):
        self.start_time = time.time()
        self.fault_mode = None
        self.last_val = 0.0
    
    def read(self) -> float:
        t = time.time() - self.start_time
        val = 25.0 + (5.0 * math.sin(t))

        # Logic for "stuck" fault
        if self.fault_mode == "stuck":
            return self.last_val

        self.last_val = val
        return val

    def inject_fault(self, mode: str):
        self.fault_mode = mode