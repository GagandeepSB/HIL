import asyncio
import argparse
import math
import time

from src.domains import HILProfile, available_profiles, profile_factory
from src.hardware import NullHardwareBridge
from src.logger import AsyncTelemetryLogger


async def run_profile(profile: HILProfile, cycles: int, hz: float, fast: bool = False) -> None:
    if fast and not isinstance(profile.hardware, NullHardwareBridge):
        raise ValueError("Fast replay requires simulated I/O")
    if not math.isfinite(hz) or hz <= 0:
        raise ValueError("Control-loop frequency (--hz) must be finite and greater than zero")

    logger = AsyncTelemetryLogger(
        filename=f"logs/{profile.key}_telemetry.csv",
        fieldnames=[sensor.name for sensor in profile.sensors],
    )
    worker_task = asyncio.create_task(logger.worker())
    period_s = 1.0 / hz
    start = time.perf_counter()
    fault_schedule = {(event.cycle, event.channel): event for event in profile.fault_schedule}

    print(f"{profile.name} active at {hz:g} Hz for {cycles} cycles")
    print(profile.description)

    try:
        for cycle in range(cycles):
            for sensor in profile.sensors:
                event = fault_schedule.get((cycle, sensor.name))
                if event:
                    sensor.inject_fault(event.mode)
                    print(f"[fault] cycle={cycle} channel={event.channel} mode={event.mode}")

            elapsed_s = cycle / hz if fast else time.perf_counter() - start
            frame = {sensor.name: sensor.read(elapsed_s) for sensor in profile.sensors}
            frame.update(profile.hardware.read_inputs(frame.keys()))
            result = profile.monitor.analyze(frame)
            await logger.log(frame, result.state, result.actions, elapsed_s if fast else None)

            if cycle % max(1, int(hz)) == 0 or result.state == "CRITICAL":
                worst = _worst_channel(result.channels)
                print(f"cycle={cycle:04d} state={result.state} focus={worst}")

            if result.state == "CRITICAL":
                profile.hardware.write_outputs(_critical_outputs(profile.outputs))
                print("[shutdown] critical HIL condition reached")
                break

            if not fast:
                await asyncio.sleep(max(0, start + (cycle + 1) * period_s - time.perf_counter()))
            elif cycle % 128 == 0:
                await asyncio.sleep(0)
            if worker_task.done():
                await worker_task

    finally:
        await logger.queue.put(None)
        await worker_task
        print(f"Simulation complete. Telemetry: logs/{profile.key}_telemetry.csv")


def _worst_channel(channels) -> str:
    for state in ("CRITICAL", "WARN"):
        for channel in channels:
            if channel.state == state:
                return f"{channel.channel}={channel.value:.3f} ({channel.reason})"
    if not channels:
        return "no telemetry"
    first = channels[0]
    return f"{first.channel}={first.value:.3f}"


def _critical_outputs(outputs: dict[str, float]) -> dict[str, float]:
    safe_outputs = dict(outputs)
    for name in safe_outputs:
        if "enable" in name or "contactor" in name or name == "torque_command_nm":
            safe_outputs[name] = 0.0
        if "fault" in name or "reset" in name:
            safe_outputs[name] = 1.0
    return safe_outputs


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Hardware-in-the-loop simulator")
    parser.add_argument(
        "profile",
        choices=available_profiles(),
        nargs="?",
        default="soc-gpu",
        help="HIL profile to run",
    )
    parser.add_argument("--cycles", type=int, default=200, help="Control-loop cycles to execute")
    parser.add_argument("--hz", type=float, default=100.0, help="Control-loop frequency")
    parser.add_argument(
        "--raspberry-pi",
        action="store_true",
        help="Enable Raspberry Pi hardware bridge when Pi libraries are available",
    )
    parser.add_argument("--fast", action="store_true", help="Run fixed-step simulation without sleeping")
    args = parser.parse_args()
    if args.fast and args.raspberry_pi:
        parser.error("--fast requires simulated I/O")
    if not math.isfinite(args.hz) or args.hz <= 0:
        parser.error("--hz must be finite and greater than zero")
    if args.cycles < 0:
        parser.error("--cycles must be zero or greater")
    return args


if __name__ == "__main__":
    args = parse_args()
    asyncio.run(run_profile(profile_factory(args.profile, args.raspberry_pi), args.cycles, args.hz, args.fast))
