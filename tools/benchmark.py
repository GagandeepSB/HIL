"""Measure end-to-end replay, including startup, validation and CSV close."""
import argparse
import hashlib
import json
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("--reference", type=Path, help="original executable patched for fixed-step, unpaced time")
    parser.add_argument("--repeats", type=int, default=5)
    args = parser.parse_args()
    if args.repeats < 1:
        parser.error("repeats must be positive")
    cycles = 16000
    common = ["soc-gpu", "--workload", "llm-training", "--cycles", str(cycles), "--hz", "200", "--no-stop"]
    commands = {"replay": [args.binary.resolve(), *common, "--fast"]}
    if args.reference:
        commands["reference"] = [args.reference.resolve(), *common]
    samples = {key: [] for key in commands}
    expected = None
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory, "logs/soc-gpu_cpp_telemetry.csv")
        for trial in range(args.repeats + 1):
            for key, command in commands.items():
                path.unlink(missing_ok=True)
                start = time.perf_counter()
                subprocess.run(command, cwd=directory, check=True, stdout=subprocess.DEVNULL)
                elapsed = time.perf_counter() - start
                data = path.read_bytes()
                digest = hashlib.sha256(data).hexdigest()
                if data.count(b"\n") != cycles + 1 or (expected and expected != digest):
                    raise RuntimeError(f"telemetry mismatch in {key} trial {trial}")
                expected = digest
                if trial:
                    samples[key].append(elapsed)
    times = {key: median(values) for key, values in samples.items()}
    result = dict(cycles=cycles, sha256=expected, median_seconds=times, samples_seconds=samples,
                  cycles_per_second=cycles / times["replay"])
    if args.reference:
        result["speedup"] = times["reference"] / times["replay"]
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
