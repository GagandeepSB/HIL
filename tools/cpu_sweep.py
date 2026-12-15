"""Compare synthetic CPU designs on identical, fault-free workload timelines."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import csv
import itertools
from pathlib import Path
import subprocess
import sys
import tempfile


def measure(binary, workload, config):
    cores, width, ghz = config
    with tempfile.TemporaryDirectory() as directory:
        subprocess.run(
            [binary, "soc-gpu", "--fast", "--no-faults", "--no-stop", "--workload", workload,
             "--cycles", "18000", "--hz", "200", "--cpu-cores", str(cores),
             "--cpu-width", str(width), "--cpu-ghz", str(ghz), "--telemetry-dir", directory],
            check=True, stdout=subprocess.DEVNULL,
        )
        total = peak = 0.0
        critical = count = backlog_critical = over_capacity = 0
        with Path(directory, "soc-gpu_cpp_telemetry.csv").open(newline="") as f:
            for row in csv.DictReader(f):
                count += 1
                total += float(row["cpu_retired_gips"])
                peak = max(peak, float(row["cpu_backlog_ms"]))
                backlog_critical += float(row["cpu_backlog_ms"]) > 50
                over_capacity += max(float(row["engine_busy_pct"]), float(row["nvlink_util_pct"])) > 100
                critical += row["severity"] == "CRITICAL"
        if count != 18000:
            raise RuntimeError(f"incomplete replay for {config}")
        return workload, cores, width, ghz, round(total / count, 6), peak, backlog_critical, over_capacity, critical


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("--workload", default="llm-training")
    parser.add_argument("--cores", nargs="+", type=int, default=[2, 4, 8])
    parser.add_argument("--width", nargs="+", type=int, default=[2, 4])
    parser.add_argument("--ghz", nargs="+", type=float, default=[2.4])
    parser.add_argument("--jobs", type=int, default=2)
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("jobs must be positive")
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["workload", "cores", "width", "ghz", "mean_retired_gips", "peak_backlog_ms",
                     "backlog_over_50ms_cycles", "gpu_or_nvlink_over_100pct_cycles", "bench_critical_cycles"])
    configs = itertools.product(args.cores, args.width, args.ghz)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        writer.writerows(pool.map(lambda cfg: measure(args.binary.resolve(), args.workload, cfg), configs))


if __name__ == "__main__":
    main()
