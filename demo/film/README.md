# One Bit

[Watch the film](one-bit.mp4) · [English captions](one-bit.vtt) · [Chapter index](chapters.json) · [Benchmark snapshot](benchmark.json)

A six-minute film about the difference between a completed operation and a correct answer. Playback is 1920 × 1080 at 24 fps. The MP4 includes English subtitles and 32 chapters. For local playback, open it directly in a player with H.264 and AAC support.

## What was captured

- **Opening** — The [PicoSoC testbench](../../rtl/picosoc/bench.v) reads 0xABCDEF07 with 31 wait states. Its deliberate XOR mask of 0x100 changes that to 0xABCDEE07. The checker stops simulation when the first store commits at address 0x800. Clock 0 is the first rising edge after reset release. The film uses a read-only monitor of the bench at each rising edge. The UART trace ends at the stop bit sample.
- **CPU** — The separate [PicoRV32 replay](../../rtl/picorv32/README.md) compares architectural effects. The sum program stores and reloads 10. No RTL timing equivalence is claimed.
- **Field guide** — All 51 [fixture scenarios](../../examples/lifecycle) are evaluated clean and with the corresponding error counter changed to one. The change is synthetic. Board and platform scenes demonstrate acceptance criteria. No device measurements, layout extraction or rack telemetry were used.
- **Load experiment** — [Reproduce these model runs](../../docs/transactions.md#reproduce-the-demo-benchmark) from the repository root. The CSV digest is platform-specific. The recorded host times were taken on Linux x86-64, Intel Core Ultra 5 225F. Compare completion counts and latency separately from host cost. The link outage is a separate model experiment, independent of the injected RTL error.

## Image and audio credits

The cover compares the two recorded SRAM writes at clock 101. The film uses cropped, color-graded photographs with camera moves and typography. The pictured equipment supplies scale and context. Neither DEC Alpha nor Frontier was used to run the HIL workload.

- DEC Alpha 21066-AA die photography by Martijn Boer, public domain, via Wikimedia Commons.
- Frontier photography by Oak Ridge National Laboratory and OLCF at ORNL via Wikimedia Commons, [CC BY 2.0](https://creativecommons.org/licenses/by/2.0/). Changes include cropping, color grading, motion and overlays. No endorsement is implied.
- Original Blender Cycles renderings illustrate interconnect, wafer, package, board, server and rack geometry. These are conceptual designs.
- Original synthesized score. English narration generated locally with [Kokoro](https://huggingface.co/hexgrad/Kokoro-82M) voices af_heart and am_michael. [PicoRV32 and PicoSoC](https://github.com/YosysHQ/picorv32/tree/ef203c2b0a3fb793280f5114941416c425c5b461) by Claire Xenia Wolf and contributors, ISC.

### Photograph sources

- [DEC Alpha 21066-AA CPU die shot - 24685183237.jpg](https://commons.wikimedia.org/wiki/File:DEC_Alpha_21066-AA_CPU_die_shot_-_24685183237.jpg)

- [DEC Alpha 21066-AA CPU die shot - 24685184017.jpg](https://commons.wikimedia.org/wiki/File:DEC_Alpha_21066-AA_CPU_die_shot_-_24685184017.jpg)

- [DEC Alpha 21066-AA CPU die shot - 24685185207.jpg](https://commons.wikimedia.org/wiki/File:DEC_Alpha_21066-AA_CPU_die_shot_-_24685185207.jpg)

- [DEC Alpha 21066-AA CPU die shot - 24685187427.jpg](https://commons.wikimedia.org/wiki/File:DEC_Alpha_21066-AA_CPU_die_shot_-_24685187427.jpg)

- [DEC Alpha 21066-AA CPU die shot - 27776405589.jpg](https://commons.wikimedia.org/wiki/File:DEC_Alpha_21066-AA_CPU_die_shot_-_27776405589.jpg)

- [DEC Alpha 21066-AA CPU die shot - 27776407319.jpg](https://commons.wikimedia.org/wiki/File:DEC_Alpha_21066-AA_CPU_die_shot_-_27776407319.jpg)

- [DEC Alpha 21066-AA CPU die shot - 27776410209.jpg](https://commons.wikimedia.org/wiki/File:DEC_Alpha_21066-AA_CPU_die_shot_-_27776410209.jpg)

- [Frontier Supercomputer (2).jpg](https://commons.wikimedia.org/wiki/File:Frontier_Supercomputer_%282%29.jpg)

- [Frontier supercomputer (15).jpg](https://commons.wikimedia.org/wiki/File:Frontier_supercomputer_%2815%29.jpg)

- [Frontier supercomputer (20).jpg](https://commons.wikimedia.org/wiki/File:Frontier_supercomputer_%2820%29.jpg)

### Replay capture

The player uses [recorded signals](pins.json) for the clean and bit-8 injected runs. Each row contains the rising-edge index, UART TX, external I/O valid, external ready, bus address, write data and byte strobes. Data and addresses are hexadecimal. An x indicates an unknown value. A bus value alone does not imply a completed transfer. The input, store and UART landmarks are regression-tested by `python -m unittest demo.test_player`. Other bit masks are local arithmetic exercises without corresponding RTL recordings.

To inspect the same signals in simulation, use the [PicoSoC runner](../../rtl/picosoc/run.py) and add this passive monitor inside the testbench module. Select the last sweep combination (seed abcdef07, delay 31) and its +corrupt counterpart. Filter stdout for PIN rows.

```verilog
integer tick = 0;
always @(posedge clk) if (resetn) begin
    $display("PIN %0d %b %b %b %h %h %h", tick, tx, external_io, ready, addr, data, mask);
    tick <= tick + 1;
end
```

The [film build guide](../../cinema/README.md) contains the original scene and narration sources and the rebuild command.
