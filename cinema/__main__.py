"""Rebuild One Bit in an empty output directory."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from cinema import capture, fetch, playlist
from demo.__main__ import examples

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=Path("build/one-bit-rebuild"))
    parser.add_argument("--voice-python", type=Path, required=True)
    parser.add_argument("--rtl-source", type=Path)
    args = parser.parse_args()
    voice_python = args.voice_python.absolute()
    rtl_source = args.rtl_source.resolve() if args.rtl_source else None
    output = args.out.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("choose an empty output directory")
    env = {**os.environ, "PYTHONPATH": str(ROOT)}

    def stage(module, *arguments, python=sys.executable):
        subprocess.run([python, "-m", module, *arguments], cwd=output, env=env, check=True)

    with tempfile.TemporaryDirectory() as scratch:
        pins = capture.dumps(capture.record(Path(scratch), rtl_source))
    if pins != (ROOT / "demo/film/pins.json").read_text():
        raise ValueError("RTL capture differs from the published film")
    (output / "pins.json").write_text(pins)
    (output / "cases.json").write_text(json.dumps(examples()))
    shutil.copyfile(ROOT / "demo/film/benchmark.json", output / "results.json")
    for entry in fetch.manifest()["files"]:
        path = fetch.fetch(entry)
        shutil.copyfile(path, output / path.name)
    stage("cinema.narrate", python=voice_python)
    for scene in ("chip", "server", "board", "gate", "macro", "rack", "wafer"):
        stage("cinema.move", scene)
    stage("cinema.flow")
    stage("cinema.cut")
    stage("cinema.film", "encode")
    for name, expected in (("one-bit.vtt", playlist.captions()),
                           ("chapters.json", playlist.chapters_json())):
        if (output / name).read_text() != expected:
            raise ValueError(f"Unexpected timeline output in {name}")
    (output / "movie.mp4").rename(output / "one-bit.mp4")
    print(output / "one-bit.mp4")


if __name__ == "__main__":
    main()
