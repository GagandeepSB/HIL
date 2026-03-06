from collections import deque
import statistics

class HardwareMonitor:
    def __init__(self, window_size=10, threshold_sigma=3):
        self.buffer = deque(maxlen=window_size)
        self.threshold_sigma = threshold_sigma
        self.state = "Nominal"
    
    def analyze(self, reading: float):
        buffer_limit = self.buffer.maxlen
        if buffer_limit is not None and len(self.buffer) < buffer_limit:
            self.buffer.append(reading)
            return "INITIALIZING"
        
        mean = statistics.mean(self.buffer)

        if len(self.buffer) > 1:
            stdev = statistics.stdev(self.buffer)
        else:
            stdev = 0.1
        
        if abs(reading - mean) > (self.threshold_sigma * stdev):
            self.state = "FAULT_DETECTED"
        else:
            self.state = "NOMINAL"
            self.buffer.append(reading)

        return self.state