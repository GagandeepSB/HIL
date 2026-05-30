# Professional HIL Simulator

Comprehensive hardware-in-the-loop simulator with Python and C++ runtimes. The Python path is useful for quick experiments. The C++ path is the professional bench core intended for deterministic timing, system software validation, and realistic network/bus behavior.

- **SoC and GPU HIL**: thermal, voltage rail, power, frame latency, and PCIe error supervision for silicon validation.
- **Automotive Vehicle HIL**: vehicle speed, steering, braking, low-voltage battery, yaw rate, torque, and CAN load supervision for ECU validation.

The simulator runs without extra hardware by default. A Raspberry Pi bridge is included as a clean integration point for GPIO, PWM, ADC, I2C, SPI, or CAN adapters when you want physical I/O.

## C++ Bench Core

Build with CMake when available:

```powershell
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

This environment did not have CMake installed, so the direct MinGW build path was also verified:

```powershell
New-Item -ItemType Directory -Force build
g++ -std=c++17 -Wall -Wextra -Wpedantic -I cpp/include cpp/src/main.cpp cpp/src/domains.cpp cpp/src/network.cpp cpp/src/report.cpp cpp/src/runtime.cpp cpp/src/soc_domain.cpp cpp/src/telemetry.cpp cpp/src/workload.cpp -o build\hil-sim.exe
g++ -std=c++17 -Wall -Wextra -Wpedantic -I cpp/include cpp/tests/smoke.cpp cpp/src/domains.cpp cpp/src/network.cpp cpp/src/report.cpp cpp/src/runtime.cpp cpp/src/soc_domain.cpp cpp/src/telemetry.cpp cpp/src/workload.cpp -o build\hil-smoke-tests.exe
.\build\hil-smoke-tests.exe
```

Run the two professional profiles:

```powershell
.\build\hil-sim.exe soc-gpu --cycles 500 --hz 200
.\build\hil-sim.exe automotive --cycles 500 --hz 200
```

List and run customer workloads:

```powershell
.\build\hil-sim.exe --list-workloads
.\build\hil-sim.exe soc-gpu --workload llm-training --cycles 500 --hz 200
.\build\hil-sim.exe soc-gpu --workload multi-tenant-ai --cycles 500 --hz 200 --no-stop
.\build\hil-sim.exe automotive --workload autonomous-perception --cycles 500 --hz 200
.\build\hil-sim.exe soc-gpu --readiness-report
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

GitHub Actions runs on pull requests and pushes to `main` or `codex/**` branches:

- C++ CMake build and smoke tests on Linux and Windows.
- Representative SoC/GPU and automotive customer workload runs.
- Python compile and simulator smoke tests.
- Telemetry and binary build artifacts for triage.

Release packaging runs on `v*` tags or manual dispatch and publishes Linux and Windows simulator artifacts to a GitHub release.

## Python Prototype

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
