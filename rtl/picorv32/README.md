# PicoRV32 differential replay

[Back to HIL](../../README.md) · [Trace contract](../../docs/architecture.md#instruction-level-validation) · [Upstream RTL](https://github.com/YosysHQ/picorv32/blob/ef203c2b0a3fb793280f5114941416c425c5b461/picorv32.v)

This pre-silicon bench runs a synthesizable RV32I processor in Icarus Verilog and compares its architectural effects to the independent C++ interpreter. No FPGA is required.

![Program forks to independent RTL and C++ implementations before comparison](../../docs/figures/rtl.svg)

## Run from the repository root

Install Icarus Verilog (including `vvp`), Python 3.9+, CMake and a C++17 compiler. On Debian or Ubuntu the simulator package is `iverilog`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target hil-cpu --parallel
python3 rtl/picorv32/check.py build/hil-cpu
```

The runner downloads one ISC-licensed Verilog file from the pinned upstream revision and checks its SHA-256 before compilation. For offline runs pass `--source /path/to/picorv32.v`. The same checksum applies. No upstream RTL is vendored. Keep its copyright and permission notice when redistributing it.

| Program | Stimulus | Expected observation |
| --- | --- | --- |
| [sum.hex](../../examples/sum.hex) | Count down, branch, store and reload | 16 retirements, x3 = 10 |
| [logic.hex](logic.hex) | Negative immediate, shift, XOR, store and reload | 5 retirements, x4 = 15 |

Both end in EBREAK. Inspect `build/rtl/sum.csv` and `build/rtl/logic.csv` for the observed trace. Each positive comparison must pass before a one-bit register mutation is required to fail at the first instruction. CI archives these two clean traces.

## Scope and diagnosis

The fixture starts at PC 0 with zeroed registers, separate 4 KiB instruction and data memories and immediate memory responses. The RVFI ports expose retirement state. Only aligned word transfers are supported here. The adapter rejects unsupported masks, unknown numeric values, unexpected traps and missing terminal EBREAK. A 10,000-clock limit catches a stalled core.

On mismatch, inspect the first expected and observed CSV records printed by `hil-cpu`. Check the PC and instruction before register and memory effects. If the digest changes, inspect the upstream diff before updating both pins in [check.py](check.py).

These tests exercise two programs. They do not establish ISA compliance, cycle accuracy, multicore coherence, FPGA behavior or post-silicon evidence.
