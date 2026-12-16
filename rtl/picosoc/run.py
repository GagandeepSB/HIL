"""Compile a freestanding C HAL and check it on pinned upstream PicoSoC RTL."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import urllib.request

HERE = Path(__file__).resolve().parent
REV = "ef203c2b0a3fb793280f5114941416c425c5b461"
FILES = {
    "picosoc/picosoc.v": "86a1693c4844a0d11353e7524f38303d86be7aaf6ee82be2769c87e21b7b7be8",
    "picorv32.v": "0836050971b3c6cdd28ac3b1e5719a67fb645161912bef1e472e63995ceb0622",
    "picosoc/simpleuart.v": "6b970be4255ef5f951f80a3b0cb27f73844df94349f4e4460bc4dbc4bb49ca1b",
    "picosoc/spimemio.v": "3bbd69ef9d49ba82d0fb952a8ca68d0360f6ad4b0bb2aa55e5f1ce1744a7188e",
}
PATTERNS = [0, 0xffffffff, 0xaaaaaaaa, 0x55555555, 0x80000000, 1, 0x12345678, 0xdeadbeef]
PATTERNS += [0xabcdef00 + i for i in range(8)]


def build(*args, work):
    """Run one toolchain command inside the scratch tree."""
    subprocess.run(args, cwd=work, check=True, timeout=90)


def sources(work, source=None):
    """Copy or download the pinned upstream RTL, verifying every digest."""
    for name, digest in FILES.items():
        if source:
            data = (source / name).read_bytes()
        else:
            url = f"https://raw.githubusercontent.com/YosysHQ/picorv32/{REV}/{name}"
            with urllib.request.urlopen(url, timeout=30) as response:
                data = response.read()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"wrong source digest for {name}")
        (work / Path(name).name).write_bytes(data)


def firmware(work):
    """Compile the HAL and write the padded word image PicoSoC boots from."""
    build("zig", "cc", "-target", "riscv32-freestanding", "-mcpu=generic_rv32",
          "-Os", "-ffreestanding", "-c", HERE / "hal.c", "-o", "hal.o", work=work)
    build("zig", "ld.lld", "-Ttext=0", "--oformat=binary", "hal.o", "-o", "image", work=work)
    image = (work / "image").read_bytes()
    if not 0 < len(image) <= 2048 or len(image) % 4:
        raise ValueError("invalid firmware size")
    padded = image.ljust(4096, b"\0")
    (work / "firmware.hex").write_text("".join(
        padded[i:i+4][::-1].hex() + "\n" for i in range(0, 4096, 4)))
    return hashlib.sha256(image).hexdigest()


def compile_sim(work, bench=None):
    """Elaborate the bench against the upstream sources already in ``work``."""
    build("iverilog", "-g2012", "-s", "bench", "-o", "sim",
          *(Path(name).name for name in FILES), bench or HERE / "bench.v", work=work)


def run(work, source):
    sources(work, source)
    digest = firmware(work)
    compile_sim(work)
    observations = []
    for seed in PATTERNS:
        for delay in (0, 1, 7, 31):
            command = ["vvp", "sim", f"+seed={seed:08x}", f"+delay={delay}"]
            result = subprocess.run(command, cwd=work, capture_output=True, text=True, timeout=15)
            if result.returncode or f"PASS {seed:08x} {delay}" not in result.stdout.splitlines():
                raise RuntimeError(f"{command}: {result.stdout} {result.stderr}")
            observations.append(dict(seed=seed, wait_states=delay, uart_byte=seed & 255))
    bad = subprocess.run(command + ["+corrupt"], cwd=work, capture_output=True, text=True, timeout=15)
    if not bad.returncode or "bad SRAM store" not in bad.stdout:
        raise RuntimeError("corrupt input did not fail the expected SRAM check")
    return dict(source="rtl", revision=REV, firmware_sha256=digest,
                matched=observations, rejected_corruption=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, help="offline upstream checkout")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        print(json.dumps(run(Path(temp), args.source), indent=2))
