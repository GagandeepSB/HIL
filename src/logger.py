import asyncio
import csv
import aiofiles
from datetime import datetime

class AsyncTelemetryLogger:
    def __init__(self, filename="logs/telemtry.csv")L
        self.filename = filename
        self.queue = asyncio.Queue()

    
    async def log(self, value: float, status: str):
        """Non-blocking: just drops the data into a queue and returns"""
        timestamp = datetime.now().isoformat()
        await self.queue.put([timestamp, value, status])
    
    async def worker(self):
        """The background taks taht actually writes to the disk."""
        async with aiofiles.open(self.filename, mode='a', newline='') as f:
            while True:
                data = await self.queue.get()
                # Join the list into a CSV string
                line = ",".join(map(str, data)) + "\n"
                await f.write(line)
                self.queue.task_done()
