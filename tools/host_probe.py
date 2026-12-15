"""Bounded Linux host diagnostics. These are not lifecycle qualification captures."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import zlib


def worker(cpu, path, seed):
    os.sched_setaffinity(0, {cpu})
    if os.sched_getaffinity(0) != {cpu}:
        raise RuntimeError("affinity failed")
    # CRC-32/ISO-HDLC standard check value.
    if zlib.crc32(b"123456789") != 0xcbf43926:
        raise RuntimeError("CRC mismatch")
    block = bytearray(65536)
    for i in range(len(block)):
        block[i] = ((i >> 8) ^ i ^ seed) & 255
    with path.open("xb") as stream:
        stream.write(block)
        stream.flush()
        os.fsync(stream.fileno())
    print(hashlib.sha256(block).hexdigest())


def probe():
    from concurrent.futures import ThreadPoolExecutor

    cpus = sorted(os.sched_getaffinity(0))[:16]
    if len(cpus) < 2:
        raise RuntimeError("requires at least two logical CPUs")

    def check(job):
        cpu, seed = job
        path = Path(directory) / f"{cpu}-{seed}"
        start = time.monotonic_ns()
        result = subprocess.run([sys.executable, __file__, str(cpu), str(path), str(seed)],
                                check=True, capture_output=True, text=True, timeout=30)
        observed = path.read_bytes()
        finish = time.monotonic_ns()
        expected = bytes(page ^ offset ^ seed for page in range(256) for offset in range(256))
        if observed != expected or hashlib.sha256(expected).hexdigest() != result.stdout.strip():
            raise RuntimeError(f"CPU {cpu} data mismatch")
        return dict(cpu=cpu, seed=seed, elapsed_ns=finish-start, sha256=result.stdout.strip())

    with tempfile.TemporaryDirectory() as directory, ThreadPoolExecutor(max_workers=len(cpus)) as pool:
        rows = list(pool.map(check, [(cpu, seed) for seed in (0, 85, 170, 255) for cpu in cpus]))
    return dict(source="linux-host-diagnostic", kernel=os.uname().release,
                architecture=os.uname().machine, verified=rows)


if __name__ == "__main__":
    if len(sys.argv) == 1:
        print(json.dumps(probe(), indent=2))
    elif len(sys.argv) == 4:
        worker(int(sys.argv[1]), Path(sys.argv[2]), int(sys.argv[3]))
    else:
        raise SystemExit("usage: python tools/host_probe.py")
