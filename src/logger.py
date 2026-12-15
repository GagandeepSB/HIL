import asyncio
import csv
from datetime import datetime
from pathlib import Path
from typing import Iterable, Optional


class AsyncTelemetryLogger:
    def __init__(self, filename: str = "logs/telemetry.csv", fieldnames: Iterable[str] = ()):
        self.filename = Path(filename)
        self.fieldnames = list(fieldnames)
        self.queue: asyncio.Queue[Optional[dict[str, object]]] = asyncio.Queue()

    async def log(self, values: dict[str, float], state: str, actions: list[str],
                  simulated_s: Optional[float] = None) -> None:
        """Non-blocking: queue telemetry and return to the control loop."""
        timestamp = datetime.now().isoformat() if simulated_s is None else f"{simulated_s:.9f}"
        row: dict[str, object] = {
            "timestamp": timestamp,
            "state": state,
            "actions": "|".join(actions),
        }
        row.update(values)
        await self.queue.put(row)

    async def worker(self) -> None:
        """Background task that writes bench telemetry to disk."""
        self.filename.parent.mkdir(parents=True, exist_ok=True)
        headers = ["timestamp", *self.fieldnames, "state", "actions"]

        with self.filename.open(mode="w", newline="", encoding="utf-8") as f:
            writer = csv.DictWriter(f, fieldnames=headers, extrasaction="ignore")
            writer.writeheader()
            while True:
                data = await self.queue.get()
                try:
                    if data is None:
                        return
                    writer.writerow(data)
                    if self.queue.empty():
                        f.flush()
                finally:
                    self.queue.task_done()
