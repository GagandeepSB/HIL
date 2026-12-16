"""Record the PicoSoC bus pins the film replays, from the real RTL bench.

The demo player ships ``demo/film/pins.json``: one row per rising clock edge of
a clean run and of the bit-8 fault. This module regenerates that file from
``rtl/picosoc/bench.v`` and the pinned upstream RTL, so the recorded signals can
be re-derived instead of trusted.

The bench is a copy of the regression bench with one monitor added. The monitor
only prints; it never drives the design.
"""
from __future__ import annotations

import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parent.parent
BENCH = ROOT / "rtl" / "picosoc" / "bench.v"
SEED = 0xABCDEF07
WAIT_STATES = 31
SIGNALS = ["tick", "tx", "external", "ready", "address", "writeData", "writeMask"]
MONITOR = """
    integer tick = 0;
    always @(posedge clk) if (resetn) begin
        $display("PIN %0d %b %b %b %h %h %h",tick,tx,external_io,ready,addr,data,mask);
        tick <= tick+1;
    end
"""


def picosoc():
    """Import the RTL runner next to the bench so both share pinned sources."""
    path = ROOT / "rtl" / "picosoc" / "run.py"
    spec = importlib.util.spec_from_file_location("picosoc_run", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def instrument(source: str) -> str:
    """Append the pin monitor to the regression bench."""
    if source.count("endmodule") != 1:
        raise ValueError("bench.v must hold exactly one module")
    if "PIN " in source:
        raise ValueError("bench.v already records pins")
    return source.rstrip().removesuffix("endmodule") + MONITOR + "endmodule\n"


def rows(stdout: str) -> list[list[str]]:
    """Parse monitor lines into [tick, tx, external, ready, address, data, mask]."""
    result = []
    for line in stdout.splitlines():
        if not line.startswith("PIN "):
            continue
        fields = line.split()[1:]
        if len(fields) != len(SIGNALS):
            raise ValueError(f"malformed pin row: {line}")
        result.append(fields)
    ticks = [int(r[0]) for r in result]
    if ticks != list(range(len(result))):
        raise ValueError("pin ticks are not a contiguous run from zero")
    return result


def record(work: Path, source: Path | None = None) -> dict:
    """Run the clean and corrupted trials and return the pin capture."""
    rtl = picosoc()
    rtl.sources(work, source)
    rtl.firmware(work)
    bench = work / "instrument.v"
    bench.write_text(instrument(BENCH.read_text(encoding="utf-8")), encoding="utf-8")
    rtl.compile_sim(work, bench)

    def vvp(*extra: str) -> subprocess.CompletedProcess:
        return subprocess.run(["vvp", "sim", f"+seed={SEED:08x}",
                               f"+delay={WAIT_STATES}", *extra],
                              cwd=work, capture_output=True, text=True, timeout=60)

    clean = vvp()
    if clean.returncode:
        raise RuntimeError(f"clean run failed: {clean.stdout} {clean.stderr}")
    fault = vvp("+corrupt")
    if not fault.returncode or "bad SRAM store" not in fault.stdout + fault.stderr:
        raise RuntimeError("corruption did not fail the expected SRAM store check")
    return dict(seed=f"{SEED:08x}", waitStates=WAIT_STATES,
                edge="posedge after reset, zero based", signals=SIGNALS,
                clean=rows(clean.stdout), corrupt=rows(fault.stdout))


def dumps(recorded: dict) -> str:
    """The shipped pins file: compact JSON, stable key order, final newline."""
    return json.dumps(recorded, separators=(",", ":")) + "\n"


def main() -> int:
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=ROOT / "demo" / "film" / "pins.json")
    parser.add_argument("--source", type=Path, help="offline upstream checkout")
    parser.add_argument("--check", action="store_true",
                        help="compare with the shipped capture instead of writing")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        captured = record(Path(temp), args.source)
    text = dumps(captured)
    if args.check:
        shipped = args.out.read_text(encoding="utf-8")
        if shipped != text:
            print(f"{args.out} does not match the RTL capture")
            return 1
        print(f"{args.out}: {len(captured['clean'])} clean and "
              f"{len(captured['corrupt'])} fault edges match the RTL capture")
        return 0
    args.out.write_text(text, encoding="utf-8")
    print(args.out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
