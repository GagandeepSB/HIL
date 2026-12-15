# PicoSoC HAL regression

[Upstream PicoSoC](https://github.com/YosysHQ/picorv32/tree/ef203c2b0a3fb793280f5114941416c425c5b461/picosoc) integrates PicoRV32, on-chip memory, UART and a serial flash controller. This bench boots compiled [C firmware](hal.c) from preloaded SRAM with the reset vector at zero. SPI flash boot is outside the test.

Install Icarus Verilog and Zig 0.14.1 on PATH. From the project root run:

```sh
python rtl/picosoc/run.py > picosoc.json
```

The runner checks SHA-256 digests for four upstream files before compilation. Supply an offline checkout with `--source DIR` or let it download those files. No upstream source is redistributed.

Each of 16 inputs runs at 0, 1, 7 and 31 extra bus cycles. The test peripheral supplies a word at 0x03000000 and accepts a completion signature at 0x03000004. The bench independently checks 32 ordered SRAM writes and reverse reads, samples UART start, data and stop bits at the pin, and bounds execution to 20,000 clocks. A final input corruption must trigger the SRAM store checker. The JSON lists the verified stimulus combinations and expected UART bytes.

These are parameterized RTL trials, separate from CPU retirement lockstep. They do not test physical boards, external flash, interrupts, DMA or operating-system integration. The scratch range and test peripheral are fixture-specific. Do not flash this image to a board without adapting the memory map and boot path.
