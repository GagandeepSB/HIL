# HIL · SoC and automotive validation

[![CI](https://github.com/GagandeepSB/HIL/actions/workflows/ci.yml/badge.svg)](https://github.com/GagandeepSB/HIL/actions/workflows/ci.yml)
[Architecture](docs/architecture.md) · [Bench operations](docs/operations.md) · [PicoRV32 RTL](rtl/picorv32/README.md) · [Lifecycle evidence](docs/lifecycle.md)

Run deterministic fault scenarios, explore SoC timing and compare a RISC-V instruction trace with a real CPU design. The default runs use simulated inputs. Physical bench work requires a configured bridge and independent observations from the target.

## One Bit · A silicon validation film

[![Watch One Bit. A single changed bit stops the first SRAM store.](demo/film/preview.gif)](demo/film/one-bit.mp4)

[**Watch or download the film**](demo/film/one-bit.mp4) · [Captions and sources](demo/film/README.md) · [Interactive player](demo/README.md)

Watch the first incorrect store on PicoSoC, decode the UART pin, then tour 17 domains across three phases. The film ends with a controlled link outage in the transaction model. The chaptered MP4 is 6 min 25 s, about 82 MiB. If GitHub shows a file-size notice, choose **Download raw file**.

![Three paths from bench inputs, transaction requests and programs to their respective evidence](docs/figures/execution.svg)

## Play offline

After cloning or extracting the repository, open [demo/index.html](demo/index.html) in a browser. GitHub shows the HTML source in its file viewer. The local player takes you into the lab after the credits. Scrub the captured signals, flip bits, and look for three hidden discoveries. No install or server is needed. For just the player, download the **one-bit-player** artifact from a successful [CI run](https://github.com/GagandeepSB/HIL/actions/workflows/ci.yml) and extract it first.

## Quick start

Use CMake 3.16+, a C++17 compiler with floating-point `std::to_chars` and Python 3.9+. From the repository root, build and run the software suites.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DHIL_REQUIRE_REPLAY_TESTS=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
python -m unittest discover -s tests
```

For a multi-configuration Windows build, use `build/Release/hil-sim.exe` and the corresponding paths for the other executables. For C++ only, omit `-DHIL_REQUIRE_REPLAY_TESTS=ON`. Python integration tests are skipped if Python is unavailable.

### Run a first experiment

```sh
./build/hil-sim soc-gpu --fast --cycles 500 --hz 200 --no-stop
./build/hil-soc 4 1000 build/requests.csv
./build/hil-cpu examples/sum.hex > build/reference.csv
```

| Question | Read this output | Guide |
| --- | --- | --- |
| Did an injected fault trigger a safety action? | Cycle severity and actions in `logs/soc-gpu_cpp_telemetry.csv` | [Bench profiles and fault injection](docs/operations.md) |
| How much work finished in one second? | Completion counts, pending requests and p99 latency on stdout. The CSV contains terminal records only. | [Transaction model and assumptions](docs/transactions.md) |
| Which instruction changed the result? | The sum program writes 10 to x3 and ends at EBREAK. | [Instruction trace format](docs/architecture.md#instruction-level-validation) |

## Check a CPU design against the interpreter

With Icarus Verilog and `vvp` on PATH, run the [PicoRV32 differential bench](rtl/picorv32/README.md). The first run fetches a pinned, checksum-verified [PicoRV32](https://github.com/YosysHQ/picorv32) Verilog source file. The guide includes offline instructions.

```sh
python rtl/picorv32/check.py build/hil-cpu
```

![PicoRV32 and hil-cpu execute the same program independently and compare their effects](docs/figures/rtl.svg)

The two fixtures cover a small RV32I subset. Agreement measures architectural effects on those programs. Timing, ISA compliance and physical silicon require separate validation.

## Validation and evidence

- **Software changes** go through [CI](.github/workflows/ci.yml) for Linux and Windows builds, regression and system tests, sanitizers, coverage, mutation testing and RTL replay. See the [test audit](docs/test-audit.md).
- **Silicon validation** uses [51 phase-specific scenarios across 17 domains](docs/lifecycle.md). Generate a plan with `python src/lifecycle.py post-silicon --plan`. Fixture results exercise the validator only.
- **Timing correlation** requires paired terminal traces from independent runs. [Compare the held-out observations](docs/transactions.md#compare-with-rtl-or-hardware) and account for pending work separately.

## Repository map

| Location | Responsibility |
| --- | --- |
| [cpp/include/hil](cpp/include/hil) and [cpp/src](cpp/src) | Bench interfaces, profiles, runtimes and command-line tools |
| [cpp/include/hil/soc](cpp/include/hil/soc) | Event scheduling, memory, CPU, mesh, coherency, firmware, thermal and RAS models |
| [rtl](rtl/picorv32) | RTL fixture and retirement trace adapter |
| [src](src) | Python simulator, bridge, lifecycle validation and trace comparison |
| [cpp/tests](cpp/tests) and [tests](tests) | Software tests and executable contracts |
| [tools](tools) and [examples](examples) | Benchmarks, audits, sweeps and sample inputs |

Run the [PicoSoC firmware regression](rtl/picosoc/README.md) to exercise compiled C, on-chip SRAM, UART and a wait-state peripheral in RTL.
