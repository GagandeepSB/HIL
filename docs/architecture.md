# HIL architecture

[Quick start](../README.md) · [Operations](operations.md) · [Transaction model](transactions.md) · [RTL bench](../rtl/picorv32/README.md)

![Inputs and outputs for hil-sim, hil-soc and hil-cpu](figures/execution.svg)

Choose a path by the observation you need. The bench samples signals at fixed intervals. The transaction simulator advances to events. The instruction interpreter checks architectural effects against an optional external trace. Each has its own clock and output contract.

## Profile Layer

Each domain profile declares:

- components under test
- telemetry channels and engineering units
- nominal, warning, and critical thresholds
- deterministic signal models
- virtual networks and bus capacity
- watchdogs
- scheduled faults
- warning and critical safety actions

## SoC Domain Readiness

The SoC validation domain registry is the prerequisite layer for bring-up, mesh stress, and PnP. Bring-up should not invent one-off checks; it should consume these domain definitions and ask whether each prerequisite is ready.

See the [lifecycle evidence guide](lifecycle.md) for phase-specific checks. The SoC profile includes firmware and supports an optional CPU domain. Automotive retains the original shared domain set.

Current domains:

- CPU (optional): retirement, stalls, utilization and backlog.
- Firmware (SoC): GSP heartbeat and reset counters.

- Reset: reset topology, warm/cold reset behavior, retention restore, reset storms.
- Power Management: rails, DVFS, clock gating, thermal policy, low-power states.
- Memory: DRAM PHY training, ECC, bandwidth, QoS, address decode.
- Fabric: NoC/mesh routing, arbitration, QoS, credits, deadlock freedom.
- Coherency: snoops, cache states, atomics, barriers, stale-line prevention.
- Concurrency: all-domain activity, interrupt pressure, DMA backpressure, deadline misses.
- HSIO: PCIe/CXL, USB, Ethernet MAC/PHY, SerDes margining, retimers.
- HIOP: host I/O processor, mailbox ABI, doorbells, MSI routing, host ownership handoff.
- Ubox: uncore configuration, straps, fuses, debug access, lifecycle state.
- RAS: ECC, poison containment, fatal routing, crashdump preservation.
- Accelerator: GPU/NPU/DLA/media/display engines, queues, preemption, MMU faults.
- Security: secure boot, rollback prevention, key ladder, firewalls, debug policy.
- PnP: perf-per-watt, idle power, wake latency, thermal and sustained performance behavior.
- EMU: emulator/prototype transactors, trace streams, assertions, speed adapters.
- Telemetry: evidence capture, timestamp correlation, trace windows, dropped health packets.

Every domain contains:

- dependencies on other domains
- external and internal interfaces
- counters with nominal, warning, and critical thresholds
- validation checks that consume those counters
- fault modes that can be injected later by bring-up, mesh, and PnP orchestration
- bring-up criticality

The smoke test enforces that every domain dependency resolves and every required domain counter is materialized as both a telemetry channel and a signal model. This prevents the higher-level flows from depending on invisible or missing evidence.

The current profiles are:

- `soc-gpu`: GSP firmware, Linux kernel driver, PMIC, thermal controller, render workload agent, PCIe root complex, and NVLink fabric.
- `automotive`: ADAS compute, vehicle control ECU, body domain controller, gateway ECU, drive-by-wire plant, GNSS/IMU source, and safety supervisor.

## System Software Emphasis

The SoC/GPU profile includes channels for interrupt latency, DMA faults, IOMMU TLB miss pressure, firmware heartbeat timing, GPU reset count, PCIe replay counters, NVLink CRC errors, and crashdump policy actions.

The automotive profile includes safety heartbeat timing, perception latency, DDS drops, SOME/IP latency, GNSS age, contactor state, CAN load, torque command, and fault-lamp state.

## Networking Emphasis

The virtual network layer models bus type, bandwidth, latency, jitter, packet loss, bus-off behavior, transmitted frames, dropped frames, rolling latency, and utilization. This keeps networking visible in the bench telemetry instead of treating it as an invisible implementation detail.

Supported modeled transports:

- CAN-FD
- Automotive Ethernet
- SOME/IP
- DDS
- UDP telemetry
- PCIe
- NVLink
- I2C
- SPI
- GPIO

## Customer AI Workloads

Customer workloads are modeled as named workload packs with phases, required domains, network dependencies, success criteria, steady-state pressure, and per-phase telemetry overrides.

Current workload packs:

- `llm-training`: tensor saturation, HBM pressure, NVLink collectives, checkpoint I/O, ECC/RAS sensitivity.
- `llm-inference`: prefill bursts, decode tail latency, KV-cache pressure, DVFS response, SLO violations.
- `multimodal-rag`: vision encoder, retrieval traffic, text decode, trace and network pressure.
- `autonomous-perception`: sensor ingress, perception fusion, planning/control, DDS drops, CAN-FD load, blackbox logging.
- `robotics-edge-ai`: SLAM, servo-loop timing, DVFS/wake latency, intermittent uplink.
- `graphics-ai-upscale`: rendering, AI upscaling/frame generation, shader stutter, preemption latency.
- `multi-tenant-ai`: training, inference, checkpointing, isolation probes, telemetry pressure, security/RAS containment.

When a workload is selected with `--workload`, the runtime samples its active phase and injects pressure into domain counters. AI workloads drive metrics such as tokens per second, batch size, p99 latency, SLO violation count, engine busy percentage, HBM bandwidth, mesh utilization, DMA backpressure, telemetry drops, RAS counters, PCIe replay counters, and perf-per-watt.

## Hardware Expansion

The Python `RaspberryPiBridge` is the integration point for physical I/O. For a professional bench, the next likely additions are:

- `python-can` or SocketCAN for CAN-FD traffic
- `spidev` for ADC and DAC boards
- `smbus2` for PMIC and sensor emulation
- GPIO relays for power and reset fault insertion
- PTP or monotonic-clock correlation between the Pi and the device under test

C++ callers can implement `hil::HardwareBridge` and pass it to `BenchRuntime::run` in paced mode. Return measured signal overrides in profile units. They take precedence over synthetic inputs. The runtime delivers safety actions synchronously before logging or stopping. The included fake bridge tests dispatch. No physical C++ driver is bundled.

## Execution and evidence

The C++ loop uses fixed simulation time and an independent steady clock for pacing. A missed deadline increments the overrun count without skipping simulated steps. The summary counts warning and critical cycles separately. This is best-effort scheduling on a host OS.

Each run binds signals, validation counters and CSV columns to stable map nodes. Inactive workload fields stay empty. Faults are sorted once by cycle and resolved to signal or network targets. A missing required counter or incompatible fault target fails setup. Pressure floors are rebound when domain pressure changes. Time-dependent phase overrides are evaluated every step. Sensor faults apply to the workload stimulus, except that clock skew selects a shifted sensor reading. A dropped or stuck signal therefore remains visible during an override. Network accounting uses the same delivery model as queued publications without retaining payloads the runtime would discard.

Thresholds and rolling anomalies select safety actions. The detector excludes outliers from the window, updates mean and sample variance on replacement and recomputes them once per window to limit drift. Critical domain thresholds participate in the stop policy. The registry checks counter coverage. Its textual objectives and workload success criteria still describe intended validation, and do not constitute executed firmware tests. CSV includes every step. Console focus is rate limited to the first critical event and periodic updates.

## CPU model

The optional CPU domain estimates steady execution within each sampling interval. It defaults to four cores, four-wide issue and 2.4 GHz. Supported ranges are 1–256 cores, width 1–16 and 0.1–10 GHz. Parameters are illustrative and have no calibration to a particular chip.

Host demand in billions of instructions per second is 1 plus three times workload intensity plus 20,000 instructions per interrupt. The model scales clock frequency with thermal throttling, capped at 95% throttling. Memory traffic relative to 1,600 GB/s sets the miss rate between 2 and 12 misses per thousand instructions. Mesh utilization sets miss latency between 35 and 100 ns. The model adds serialized miss cycles and a fixed branch cost of 0.005 mispredictions per instruction at 12 cycles each to the inverse issue width.

Active IPC is the inverse of this CPI. Peak service rate is active IPC times effective GHz times core count. Unserved instructions carry into the next interval. Backlog is the estimated time to drain at the current rate with no new arrivals. Backlog above 50 ms trips critical policy. The model assumes fully parallel host work, and excludes instruction decoding, cache tags, speculative execution and explicit memory-level parallelism. Use it for sensitivity experiments. Actual processor validation needs reference traces or measurements.

## Reproducing the benchmark

The benchmark compares 16,000 cycles of the training workload at 200 Hz, continuing through scheduled faults. To isolate runtime cost, create a temporary reference from the starting revision with just two timing edits. Run these commands on Linux from the repository root after building Release.

```sh
ref=$(mktemp -d)
git archive 15a0fe6 | tar -xC "$ref"
sed -i 's/const Seconds time_s = .*/const Seconds time_s = cycle \/ options_.hz;/;s/if (sleep_for.count() > 0)/if (false)/' "$ref/cpp/src/runtime.cpp"
cmake -S "$ref" -B "$ref/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$ref/build" --parallel
python tools/benchmark.py build/hil-sim --reference "$ref/build/hil-sim" --repeats 7
```

The timer covers process startup through CSV close with console output redirected. It excludes reading and hashing the resulting file. Each executable gets a warmup. The script alternates the two executables and rejects any differing trace before reporting median wall times. Use the same compiler, standard library and machine for both builds. Random distribution implementations and floating-point formatting can vary across platforms. Other workloads can intentionally differ where a scheduled fault was previously overwritten.

## Instruction-level validation

Use `hil-cpu` for short, single-core programs. The SoC bench still uses the queue model for long workload sweeps. The two models run separately. The instruction runner takes a sequence of eight-digit hex words separated by whitespace, with the first instruction at PC 0. Reset clears all registers and 4 KiB of little-endian data RAM. Code lives in separate read-only storage. Misaligned loads and stores trap. By default the runner stops after 100,000 attempted steps. Set `--limit N` to change this bound.

The core implements the integer ALU, immediate ALU, LUI, AUIPC, all six conditional branches, JAL, JALR, byte/halfword/word loads and stores, ECALL and EBREAK using the [RV32I base specification](https://docs.riscv.org/reference/isa/v20260120/unpriv/rv32.html) and [instruction encodings](https://docs.riscv.org/reference/isa/v20260120/unpriv/rv-32-64g.html). FENCE, extensions, privileged state, interrupt delivery, translated addresses and multicore ordering are outside the model. Unsupported encodings trap as illegal. This is a bounded test environment, with no operating system or trap handler.

### Connecting an RTL or hardware trace

Export one row per committed instruction plus the terminal trap, with this exact header and unsigned decimal values. The CSV goes to stdout. Timing and mismatch diagnostics go to stderr.

```csv
pc,instruction,next_pc,rd,result,memory,address,bytes,data,trap
0,4194451,4,1,4,-,0,0,0,-
```

- Use byte PCs and the raw instruction word. Use zero for rd and result when the instruction does not write a register, including x0 writes.
- Memory is R, W or a dash. Supply the effective byte address, size and raw transferred bits before load sign extension. Unused numeric fields are zero.
- Trap is a dash or one of breakpoint, ecall, illegal, fetch-access, instruction-align, load-align, store-align, load-access and store-access. Trap rows keep the faulting PC, clear write effects and use instruction zero if fetch failed.
- Supply `--check DUT.csv` to compare normalized rows, including the terminal event. The first difference reports how many instructions matched and prints both rows. Missing or extra events fail. Exit 0 requires EBREAK and a matching trace when supplied. Exit 1 means invalid input or an I/O error. Exit 2 means mismatch, step limit or an unexpected trap.

The default serial timing observer charges one cycle per retired instruction. A 16-entry direct-mapped data cache with 16-byte lines allocates on reads and writes. Each miss costs 20 extra cycles by default, configurable with `--miss-penalty`. A 16-entry one-bit conditional branch predictor starts at not taken. Each wrong prediction costs three extra cycles. The timing observer never controls architectural state. These costs illustrate sensitivity to latency and are uncalibrated.

### In-order pipeline timing

`--pipeline forwarding` and `--pipeline interlocked` schedule the same architectural commit stream through a five-stage, single-issue timing model. It charges four fill/drain cycles per nonempty program. Each source register waits until its producer is ready. Forwarding makes ALU values available at the next issue slot and loads after two slots. Interlocked mode waits three slots for writeback. The model treats store data as an execute-stage input. Blocking data-cache misses freeze issue and outstanding dependencies. A jump or branch misprediction delays the next retired instruction by two slots. Terminal traps do not retire or charge redirect slots. Reported cycles equal retirements plus fill/drain, data stalls, redirect stalls and miss penalties.

This observer estimates timing from committed instructions. It does not execute speculative paths or implement an RTL pipeline. Architectural output must stay identical across all three modes.

### Coverage methodology

The previous automated assertions covered four distinct valid core-count, width and GHz combinations across smoke and CLI tests. The CPU matrix checks 64 combinations (1/2/4/16 cores, 1/2/4/16 issue width, 0.1/2/2.4/10 GHz), including the original four. Each configuration exercises idle, partial load, throttled overload and recovery with independently calculated service rates and conservation checks. The design count excludes invalid inputs and benchmark runs without assertions.

The ISA tests generate expected ALU results with Python integers, run directed memory and control-flow programs and corrupt trace fields to verify detection. GCC coverage counts source lines and branch outcomes in each model separately. CI requires at least 90% line coverage in the analytical model and 95% lines and 85% branch outcomes in the instruction core. These thresholds are regression checks. They do not establish ISA compliance or physical accuracy.

To reproduce on Linux with GCC, start with a fresh build directory so previous runs cannot contribute coverage.

```sh
cmake -S . -B build-coverage -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS=--coverage -DHIL_REQUIRE_REPLAY_TESTS=ON
cmake --build build-coverage --parallel
ctest --test-dir build-coverage --output-on-failure
cd build-coverage
gcov -b CMakeFiles/hil_core.dir/cpp/src/cpu.cpp.gcno CMakeFiles/hil_core.dir/cpp/src/rv32.cpp.gcno > coverage.txt
python ../tools/check_cpu_coverage.py
```

## Edit the diagrams

Open the [execution models](figures/execution.drawio), [differential replay](figures/rtl.drawio), [SRAM write](../demo/film/cover.drawio) or [read timing](../demo/signals.drawio) in draw.io Desktop. Export the SVG beside its source with the same filename. For the video poster, also export the SRAM diagram as `cover.png`.
