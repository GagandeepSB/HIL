"""Compare word-aligned PicoRV32 RVFI traces with the independent C++ interpreter."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import tempfile
import urllib.request

HERE = Path(__file__).resolve().parent
REV = "ef203c2b0a3fb793280f5114941416c425c5b461"
URL = f"https://raw.githubusercontent.com/YosysHQ/picorv32/{REV}/picorv32.v"
SHA = "0836050971b3c6cdd28ac3b1e5719a67fb645161912bef1e472e63995ceb0622"
HEADER = "pc,instruction,next_pc,rd,result,memory,address,bytes,data,trap"


def normalize(output):
    rows = [HEADER]
    for line in output.splitlines():
        if not line.startswith("RVFI "):
            continue
        pc, insn, npc, rd, result, addr, rm, wm, read, write, trap = map(int, line.split()[1:])
        if (rm, wm) not in {(0, 0), (15, 0), (0, 15)} or (rm or wm) and addr % 4:
            raise ValueError("expected aligned word accesses")
        if trap and insn != 0x00100073:
            raise ValueError("unexpected RTL trap")
        fields = (pc, insn, npc, rd, result, "R" if rm else "W" if wm else "-",
                  addr if rm or wm else 0, 4 if rm or wm else 0, read if rm else write if wm else 0,
                  "breakpoint" if trap else "-")
        rows.append(",".join(map(str, fields)))
    if not rows[-1].endswith(",breakpoint"):
        raise ValueError("missing terminal EBREAK")
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cpu", type=Path)
    parser.add_argument("--source", type=Path, help="offline copy of pinned picorv32.v")
    parser.add_argument("--out", type=Path, default=Path("build/rtl"))
    args = parser.parse_args()
    if args.source:
        source = args.source.read_bytes()
    else:
        with urllib.request.urlopen(URL, timeout=30) as response:
            source = response.read()
    if hashlib.sha256(source).hexdigest() != SHA:
        raise ValueError("PicoRV32 source digest mismatch")
    args.out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / "picorv32.v").write_bytes(source)
        subprocess.run(["iverilog", "-g2012", "-DRISCV_FORMAL", "-s", "bench", "-o", "sim",
                        "picorv32.v", HERE / "bench.v"], cwd=work, check=True, timeout=60)
        for program in (HERE.parents[1] / "examples/sum.hex", HERE / "logic.hex"):
            words = program.read_text().split()
            if not 1 <= len(words) <= 1024 or not all(re.fullmatch("[0-9a-fA-F]{8}", w) for w in words):
                raise ValueError("invalid ROM image")
            (work / "program.hex").write_text("\n".join(words + ["00000000"] * (1024-len(words))) + "\n")
            raw = subprocess.check_output(["vvp", "sim"], cwd=work, text=True, timeout=30)
            rows = normalize(raw)
            trace = args.out / (program.stem + ".csv")
            trace.write_text("\n".join(rows) + "\n")
            command = [args.cpu.resolve(), program, "--check"]
            subprocess.run(command + [trace], check=True, stdout=subprocess.DEVNULL, timeout=10)
            # A flipped register bit must fail for the expected reason.
            first = rows[1].split(",")
            first[4] = str(int(first[4]) ^ 1)
            rows[1] = ",".join(first)
            bad = work / "corrupt.csv"
            bad.write_text("\n".join(rows) + "\n")
            check = subprocess.run(command + [bad], capture_output=True, text=True, timeout=10)
            if check.returncode != 2 or "mismatch after 0 retired" not in check.stderr:
                raise RuntimeError("corrupted register trace escaped detection")
            print(f"{program.name}: {len(rows)-2} retirements + EBREAK matched, corruption rejected")


if __name__ == "__main__":
    main()
