# Silicon to service · Offline explorer

## Watch and interact

Open [index.html](index.html) in your local checkout, or extract the one-bit-player CI artifact and open its index.html. Keep the film directory beside it. The player uses a recorded run. Choose a chapter or jump straight into the lab. At the end of the credits, focus moves to the captured signal viewer. The local bit-flip sandbox can select the two recorded masks. Other masks only change the displayed word. Three discoveries are hidden in the controls.

## Benchmark this computer

Build [the Release binaries](../README.md#quick-start) and run `python -m demo build/hil-soc` from the repository root. On Windows use `build/Release/hil-soc.exe`. Open the printed file URL. The HTML contains the rendered artwork, samples, digests and all decisions. No network connection or web server is needed. The Linux software CI job also publishes this file as the offline-explorer artifact.

1. Toggle one and two cores. Compare the queue rejections with the work remaining at the one-second boundary. Turn the link off to see why an empty latency population has no percentile.
2. Select any domain. Each phase starts from a [synthetic fixture](../examples/lifecycle). Select **Inject one error** and inspect the modified JSON. Each error counter must be zero, even when the completion count is perfect.
3. Select **Restore fixture** to return to the baseline. The generator runs the Python validator on clean and modified inputs ahead of time. The controls switch between these recorded decisions.

Run `python tools/demo_benchmark.py build/hil-soc` for machine-readable output. Host times vary by machine. See [methodology](../docs/transactions.md#reproduce-the-demo-benchmark) and [hardware evidence requirements](../docs/lifecycle.md).

The explorer header shows the first external read. PicoSoC requests data at clock 13 and the testbench asserts ready at clock 44. The player uses recorded PicoSoC traces.
