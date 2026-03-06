import asyncio
from src.sensors import ThermalSensor
from src.controller import HardwareMonitor
from src.logger import AsyncTelemetryLogger

async def run_sim():
    sensor = ThermalSensor()
    monitor = HardwareMonitor()
    logger = AsyncTelemetryLogger()

    # start the background logger wroker
    worker_task = asyncio.create_task(logger.worker())

    print("HIL Simulator Active. Recording at 100Hz...")

    try:
        for i in range(200): # run for 200 cycles
            if i == 100:
                sensor.inject_fault("stuck")

            val = sensor.read()
            status = monitor.analyze(val)

            # Log data asynchronously (does not block the loop)
            await logger.log(val, status)

            if status == "FAULT_DETECTED":
                print(f"\n[!] SHUTDOWN: Anomaly caught at cycle {i}")
                break

            await asyncio.sleep(0.01) # 100Hz frequency
    
    finally:
        worker_task.cancel()
        print("Simulation Complete. Check logs/telemetry.csv")

if __name__ == "__main__":
    asyncio.run(run_sim())
