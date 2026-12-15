# Professional HIL Simulator

Comprehensive hardware-in-the-loop simulator with Python and C++ runtimes. The Python path is useful for quick experiments. The C++ path is the professional bench core intended for deterministic timing, system software validation, and realistic network/bus behavior.

- **SoC and GPU HIL**: thermal, voltage rail, power, frame latency, and PCIe error supervision for silicon validation.
- **Automotive Vehicle HIL**: vehicle speed, steering, braking, low-voltage battery, yaw rate, torque, and CAN load supervision for ECU validation.

The simulator runs without extra hardware by default. A Raspberry Pi bridge is included as a clean integration point for GPIO, PWM, ADC, I2C, SPI, or CAN adapters when you want physical I/O.

## C++ Bench Core

Build the optimized bench and run the full test suite with CMake, a C++17 compiler with floating-point `std::to_chars` support and Python 3.9+.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DHIL_REQUIRE_REPLAY_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
python -m unittest discover -s tests
```

For a C++-only build omit `-DHIL_REQUIRE_REPLAY_TESTS=ON`. CMake includes the replay suite whenever Python is available. With a multi-configuration generator use `build/Release/hil-sim.exe` in the commands below.

### Lifecycle validation

[Check evidence across 17 SoC domains](docs/lifecycle.md) for pre-silicon verification, post-silicon bring-up and platform integration. The 51 scenarios include firmware, mesh and CPU. Software CI uses labeled synthetic fixtures. Hardware results require separate evidence from the target.

```sh
python src/lifecycle.py post-silicon --plan
python src/lifecycle.py platform --fixture --evidence examples/lifecycle/platform.json
```

### Instruction-level CPU validation

Run a small RV32I program and record each register, memory and control-flow effect. The supplied program sums four integers, writes 10 to RAM, loads it back into x3 and stops on EBREAK.

```sh
./build/hil-cpu examples/sum.hex > reference.csv
./build/hil-cpu examples/sum.hex --pipeline forwarding --check reference.csv > pipeline.csv
./build/hil-cpu examples/sum.hex --miss-penalty 0 --check reference.csv > replay.csv
```

For hardware validation, replace `reference.csv` in the second command with a normalized trace from the device or RTL simulator. The two commands above only check replay consistency. See [trace format, supported instructions and limitations](docs/architecture.md#instruction-level-validation).

### Offline replay and CPU experiments

```sh
./build/hil-sim soc-gpu --fast --workload llm-training --cycles 16000 --hz 200 --no-stop
./build/hil-sim soc-gpu --fast --cpu-cores 8 --cpu-width 4 --cpu-ghz 2.4 --workload llm-inference --no-faults --cycles 16000 --no-stop
python tools/cpu_sweep.py build/hil-sim --cores 2 4 8 --width 2 4 --jobs 2
python tools/benchmark.py build/hil-sim
```

- C++ samples at `cycle / hz`. Default execution waits for absolute deadlines. `--fast` removes waiting while retaining every simulated step, network update, validation and CSV row.
- `--no-stop` continues after critical events. `--fail-on-critical` returns 2 if any occurred, including when continuing. Configuration or I/O errors return 1. `--no-faults` disables scheduled injections. Workload and sensor limits still apply.
- Use `--telemetry-dir DIR` per concurrent run or `--no-csv` for validation without a trace. The benchmark includes CSV, one warmup, repeated process launches and a row count and digest check. See [benchmark methodology](docs/architecture.md#reproducing-the-benchmark).
- `--cpu` enables the optional SoC host model. Any CPU parameter also enables it. The sweep runs 90 simulated seconds per configuration with scheduled faults off, in separate temporary directories. It reports throughput, peak queued work, cycles above 50 ms of backlog and critical cycles across the whole bench. Training jitter can drive synthetic GPU busy or NVLink utilization above 100%. The sweep counts those cycles separately to expose unrealistic input values. Counts can overlap. These are estimates from a synthetic model. See [CPU assumptions](docs/architecture.md#cpu-model).

Run the two professional profiles:

```powershell
./build/hil-sim soc-gpu --cycles 500 --hz 200
./build/hil-sim automotive --cycles 500 --hz 200
```

List and run customer workloads:

```powershell
./build/hil-sim --list-workloads
./build/hil-sim soc-gpu --workload llm-training --cycles 500 --hz 200
./build/hil-sim soc-gpu --workload multi-tenant-ai --cycles 500 --hz 200 --no-stop
./build/hil-sim automotive --workload autonomous-perception --cycles 500 --hz 200
./build/hil-sim soc-gpu --readiness-report
```

The C++ runtime models:

- deterministic control-loop execution with per-cycle telemetry
- threshold and rolling statistical anomaly detection
- scheduled fault injection for sensors and networks
- safety policies and commanded safe-state actions
- system software channels such as watchdogs, interrupts, DMA faults, IOMMU pressure, firmware heartbeats, and crashdump triggers
- network and bus behavior for CAN-FD, Automotive Ethernet, SOME/IP, DDS, UDP telemetry, PCIe, NVLink, I2C, SPI, and GPIO
- a SoC domain readiness layer covering HSIO, Memory, Concurrency, Coherency, Ubox, HIOP, RAS, Accelerator, PM, Reset, PnP, EMU, Security, Fabric, and Telemetry
- customer AI workload pressure for LLM training, LLM inference, multimodal RAG, autonomous perception, robotics edge AI, graphics plus AI upscaling, and multi-tenant cloud AI

## CI/CD

Run `python tools/mutation_audit.py > mutation-results.json` to check that known regressions break the intended tests in a disposable copy. See the [test effectiveness audit](docs/test-audit.md).

GitHub Actions runs on pull requests and pushes to `main` or `codex/**` branches:

- C++ CMake build and smoke tests on Linux and Windows.
- All seven workloads, fault boundaries, stop policies, CPU sensitivity, deterministic replay and a throughput benchmark.
- Python compilation, rolling statistics reference tests and simulator replay.
- Telemetry and binary build artifacts for triage.

Release packaging runs on `v*` tags or manual dispatch and publishes Linux and Windows simulator artifacts to a GitHub release.

## Python Prototype

Add `--fast` for offline fixed-step simulation. In this mode the timestamp column contains simulated seconds. Paced runs keep wall-clock ISO timestamps. A physical bridge requires paced execution.

```powershell
python main.py soc-gpu --cycles 200 --hz 100
python main.py automotive --cycles 200 --hz 100
```

Telemetry is written to:

```text
logs/soc-gpu_telemetry.csv
logs/automotive_telemetry.csv
logs/soc-gpu_cpp_telemetry.csv
logs/automotive_cpp_telemetry.csv
```

## Raspberry Pi Integration

Use the bridge flag when the simulator is running on a Pi with bench fixtures attached:

```powershell
python main.py automotive --raspberry-pi
```

The current `RaspberryPiBridge` gracefully falls back to simulation if Pi libraries are unavailable. Add concrete hardware reads and writes in `src/hardware.py`:

- GPIO or PWM: `gpiozero`
- ADC over SPI: `spidev`
- I2C sensors or DACs: `smbus2`
- CAN adapters: `python-can`

## Architecture

- `cpp/include/hil` and `cpp/src` contain the C++ bench core.
- `cpp/src/domains.cpp` defines the SoC/GPU and automotive profiles with components, channels, networks, watchdogs, and safety policies.
- `cpp/src/runtime.cpp` runs the deterministic bench loop and anomaly detection.
- `cpp/src/network.cpp` models virtual transport behavior and fault injection.
- `cpp/src/soc_domain.cpp` defines the SoC validation domains and their prerequisite checks.
- `cpp/src/telemetry.cpp` writes bench telemetry to CSV.
- `src/` contains the Python prototype with the same profile concept.

## Fault Injection

Each profile includes scheduled faults so test runs exercise detection and safe-state behavior:

- `stuck`: holds the last sensor value.
- `spike`: multiplies the signal to emulate transient excursions.
- `dropout`: drives the signal to zero.
- `drift`: slowly biases the signal over time.
- `packet_loss`: drops virtual network messages.
- `bus_off`: forces virtual bus silence.
- `clock_skew`: shifts timing-sensitive channels.
- `memory_poison`: injects intermittent system software fault counters.

For transaction-level CPU, memory and fabric experiments, see [hil-soc](docs/transactions.md).
