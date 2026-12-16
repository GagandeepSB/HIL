# Transaction-level SoC experiments

The C++ timeline uses unsigned integer nanoseconds. Advance to the next observation boundary to run all events through that instant. Equal timestamps execute in insertion order, including events added during dispatch. A per-advance budget bounds zero-time loops. Handlers may enqueue work but must not recursively advance the timeline. A value copy checkpoints queued events. Copy the model state with the timeline for replay.

Run `build/soc-events --benchmark` in a Release build to compare stepping every nanosecond with skipping empty time on the same 1,000-event trace spanning 10 ms. Both paths verify timestamps and a checksum. This sparse scheduler microbenchmark excludes setup and is not an end-to-end HIL speedup.

The request link has a bounded FIFO per core and rotates its starting point after each successful grant. A full FIFO rejects a new request without replacing older work. The caller controls destination readiness and the time between grants. Addresses are cache line numbers.

Memory stripes lines across banks with 128 lines per row. Bank queues overlap command time and share a serialized FCFS data bus. Periodic all-bank refresh closes rows. A corrected transfer adds 8 ns after the burst. Timings are illustrative, in ns.

Run `build/hil-soc 4 1000 trace.csv` for four cores and one second. Append `down` to lose all request transmissions. The existing LLM inference workload intensity sets synthetic arrivals, sampled every millisecond. Each transaction models a cache access followed by 10,000 serial repetitions of a three-operation dependency graph. The scoreboard uses single issue, renamed registers and ordered retirement. One transaction executes per core at a time. The CSV records terminal outcomes only. The summary counts pending work separately and reports nearest-rank p99 among completions.

This is an opt-in timing experiment. A transaction is not a measured token or a full instruction trace. The existing hil-sim telemetry and hil-cpu ISA paths remain separate.

Coherence is conservative and timing-only. A grant reserves the line until retirement or failure, even for reads. A writer invalidates matching copies at both cache levels, paying 12 ns per responding peer. Private caches store tags only. This models exclusive ownership at write retirement without dirty data, atomics or ISA memory-order semantics.

Requests route from the core tile to the service tile (0) across a four-column XY mesh. Each directed hop takes 5 ns and occupies its lane for 2 ns. Two credits return after 12 ns. An expedited traffic class gets a dedicated lane. Contending arrivals reserve in event order. Only request travel is modeled.

Set Config.timeout and Config.reboot (ns) and schedule heartbeat events through System.heartbeat. A missed feed pauses new grants during a firmware reboot. Already issued hardware work drains. Reboot rearms the deadline, stale expiry events are ignored and simultaneous events use timeline order. Zero timeout disables monitoring.

Optional Config.thermal enables per-core first-order RC heating and cooling. Idle dissipates no dynamic power. At kernel boundaries a hot core halves frequency until it cools below the lower threshold. Slow active power is 40% of nominal. No package coupling or measured constants are assumed.

Set Request.ecc to force a DRAM transaction even for a cached line. Correction adds latency and reports at data return. An uncorrectable return invalidates all copies and fails the transaction. Requests reaching the poisoned line before the timed scrub fail while other lines keep serving. Scrub models successful restoration from an assumed redundant copy. Inspect System.ras() for counts and currently poisoned lines.

## Compare with RTL or hardware

Export the same stimulus with unique IDs and common issue times in ns, plus independently observed finish times and statuses. Use the same terminal observation window and an independent count of expected terminal records. For example, run `python -m src.correlation sim.csv measured.csv --expected 1000 --calibration 100 --max-mae-ns 50`. The first 100 by issue order fit a constant median latency bias. Only the remaining paired completions contribute to raw and adjusted mean absolute error. Omit calibration to gate the unadjusted error. Any status mismatch fails even if the latency error is zero. Missing rows, malformed evidence and empty paired samples are errors.

This measures terminal records only. Check pending counts separately. A shared stimulus and independent measurement provenance must be established by the operator. Synthetic test fixtures exercise arithmetic and rejection behavior, and supply no hardware accuracy evidence.

BenchRuntime now evaluates configured watchdogs as sampled duration limits. Age and latency samples use the declared channel units (ms or us). Reaching the deadline, a negative duration or nonfinite input triggers critical policy. This checks sampled values and cannot detect a blocked host call.

BenchRuntime sends one telemetry payload per cycle. Network utilization now uses the cycle period in ms. Directly published packets with an unspecified (zero) period retain the legacy 1 ms assumption. The utilization is a smoothed per-sample estimate for a single stream. Baseline telemetry digests at other rates therefore change.

## Reproduce the demo benchmark

Build Release, then run `python tools/demo_benchmark.py build/hil-soc > build/results.json`. On Windows use `build/Release/hil-soc.exe`. Each row models one second of the same synthetic demand. Compare completed requests, rejected requests and outstanding work together. Completion latency excludes failures. The outage has no p99.

One warmup precedes five measured process launches per configuration. Host nanoseconds include startup, simulation and CSV output. Validation runs outside the timed interval and checks the trace digest across repeats, response IDs, observation window, statuses, totals and nearest-rank p99. Compare host timings on the same machine under similar load. No absolute performance threshold gates CI.

The benchmark also requires equal demand across configurations and more completions at 16 cores than at one for this fixed workload. The 2, 4 and 16 core runs can reach the same completion count.
