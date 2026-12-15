# Operation-level qualification plans

Use these plans alongside [lifecycle checks](lifecycle.md). They require observations for individual operations. They cannot control lab instruments or authenticate the source. Keep the plan independent of the DUT and freeze it before acquisition.

## Board

```sh
python -m src.campaign post-silicon > build/board-plan.json
# Configure the plan and collect the board responses before scoring.
python -m src.campaign post-silicon --plan build/board-plan.json --capture build/board-run.json
```

For every domain, repeat the existing bring-up scenario after cold start, warm start, sustained load and recovery. Use at least the lifecycle minimum per condition, with a floor of two. The template defines exactly 528 operations, including 100 interrupt trials per condition. This counts required observations, not independent test designs.

## Capture contract

Fill in target and run_id, plus a nonempty stimulus identifier, independently known expected string (such as a digest or register signature) and positive budget_ns on every plan row. The ID specifies domain, condition and ordinal. The collector must execute that condition and retain the raw lab log. Supply JSON with the same phase, target and run_id, the phase's source and an observations list. For example, one board CPU observation might be:

```json
{"id":"cpu/cold-start/0","stimulus":"core0-vector-a","observed":"0x4210","start_ns":100,"end_ns":320,"errors":0,"events":["reset","first_fetch","signature"],"metric":null}
```

Use monotonic integer nanoseconds. The metric is the measurement named by the lifecycle plan, or null when absent. Events are the exact milestones for that operation or an empty list. Missing, duplicate and extra IDs invalidate the run. Execution errors, timeouts, signature mismatches, out-of-range metrics and milestone violations fail their operation. Exit codes are 0 for success, 1 for failed observations and 2 for bad input. A source of fixture requires --fixture and cannot satisfy a board run. Project defaults need calibration against device specifications.

## Integrated platform

```sh
python -m src.campaign platform > build/system-plan.json
# Set the expected device/driver responses before running the system.
python -m src.campaign platform --plan build/system-plan.json --capture build/system-run.json
```

Use source system. Repeat all 17 platform scenarios under idle, concurrent load, after resume and during fault recovery. The 172 operation slots include ten thermal windows per condition. For CPU/GPU/DMA overlap record the measured peak simultaneous agents for each run. For suspend and resume include the ordered device milestones. Supply a system build identifier as target. Verifying the physical load and the device identities remains the collector's responsibility.

## Live Linux diagnostic

Run `python tools/host_probe.py > build/host-probe.json` on Linux with at least two allowed logical CPUs. Up to 16 CPU-affined child processes run in parallel. Each checks a known CRC, generates four 64 KiB patterns across four launches, and syncs temporary files. The parent independently generates each expected pattern and verifies the bytes and digest. Temporary files are removed on exit.

This exercises the current host's scheduler, memory and filesystem path. The filesystem may be memory-backed and reads can hit the page cache. These timings include process startup. No DRAM training, durability after power loss, hardware error injection or target board qualification is inferred.
