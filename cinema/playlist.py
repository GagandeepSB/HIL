"""Derive the film timeline, captions and chapters from the script.

The script is data: one line per scene, ``index|title|narration``. Line lengths
come from the recorded voice durations, so the timeline is a pure function of
``script/`` and this file. Given the same script, the same ``voices.json`` and
the same ``FPS``, every timestamp below is identical on any machine.
"""
from __future__ import annotations

import json
import math
from pathlib import Path
import textwrap

HERE = Path(__file__).resolve().parent
SCRIPT = HERE / "script"
FPS = 24
DOMAINS = tuple(range(7, 25))
# Scene order of the finished cut. Domain scenes run 7..24 except the removed
# 12; the release tail follows the evidence walk.
ORDER = (40, 41, 42, 43, 44, 45, 46, 51, 47,
         *(i for i in range(7, 25) if i != 12),
         48, 26, 27, 49, 50, 60)
CREDITS = ("Explore the evidence", "")


def parse(folder: Path = SCRIPT) -> dict[int, list[str]]:
    """Read the script, with the intro text overriding any duplicated scene."""
    texts = {i: line.strip().split("|") for i, line in enumerate(
        (folder / "story.txt").read_text(encoding="utf-8").splitlines())}
    for line in (folder / "intro.txt").read_text(encoding="utf-8").splitlines():
        key, heading, narration = line.strip().split("|")
        texts[int(key)] = [key, heading, narration]
    texts[60] = ["60", CREDITS[0], CREDITS[1]]
    return texts


def voices(folder: Path = SCRIPT) -> dict[int, dict[str, int]]:
    """Recorded voice clips: sample count and sample rate."""
    return {int(k): v for k, v in
            json.loads((folder / "voices.json").read_text(encoding="utf-8")).items()}


def lengths(texts=None, clips=None) -> dict[int, int]:
    """Scene length in frames."""
    texts = parse() if texts is None else texts
    clips = voices() if clips is None else clips
    result = {}
    for i in ORDER:
        if i == 60:
            result[i] = 9 * FPS
            continue
        clip = clips[i]
        seconds = clip["samples"] / clip["rate"]
        result[i] = math.ceil(max(seconds + 1.25, 12.75 if i in DOMAINS else 0) * FPS)
    return result


def timeline(texts=None, clips=None) -> dict:
    """Scene start/length and the total, all in frames."""
    lens = lengths(texts, clips)
    starts = {i: sum(lens[k] for k in ORDER[:ORDER.index(i)]) for i in ORDER}
    return dict(order=list(ORDER), lens=lens, starts=starts,
                total=sum(lens.values()))


def stamp(frames: float, full: bool = False) -> str:
    """Format a frame number as ``MM:SS`` or ``HH:MM:SS.mmm``."""
    t = frames / FPS
    if full:
        return f"00:{int(t // 60):02d}:{int(t % 60):02d}.{round(t % 1 * 1000):03d}"
    return f"{int(t // 60):02d}:{int(t % 60):02d}"


def captions(texts=None, clips=None) -> str:
    """The WebVTT sidecar, wrapped exactly as the film was cut."""
    texts = parse() if texts is None else texts
    plan = timeline(texts, clips)
    starts, lens, total = plan["starts"], plan["lens"], plan["total"]
    cues = ["WEBVTT\n"]
    for i in plan["order"]:
        narration = texts[i][2]
        start = starts[i]
        if not narration:
            continue
        clip = clips[i] if clips is not None else voices()[i]
        # Cue edges spread the narration across its clip. With 24 kHz audio and
        # 24 fps, one thousand samples is exactly one frame at every FPS below.
        assert clip["rate"] == FPS * 1000 and clip["rate"] == 24000
        frames = clip["samples"]
        lines = textwrap.wrap(narration, 72)
        consumed = 0
        for line in lines:
            x = start + 10 + round(consumed * frames / 1000 / (len(narration) + 1))
            consumed += len(line) + 1
            y = start + 10 + round(consumed * frames / 1000 / (len(narration) + 1))
            cues += [stamp(x, True) + " --> " + stamp(y, True),
                     textwrap.fill(line, 39) + "\n"]
    return "\n".join(cues)


def chapters(texts=None, clips=None) -> list[list]:
    """Chapter names with their start time in seconds."""
    texts = parse() if texts is None else texts
    plan = timeline(texts, clips)
    return [[plan["starts"][i] / FPS, texts[i][1]] for i in plan["order"]]


def chapters_json(texts=None, clips=None) -> str:
    return json.dumps(chapters(texts, clips), indent=2) + "\n"


def metadata(texts=None, clips=None) -> str:
    """ffmpeg chapter metadata for the MP4 container."""
    texts = parse() if texts is None else texts
    plan = timeline(texts, clips)
    meta = [";FFMETADATA1", "title=One Bit | Silicon to Service"]
    for i in plan["order"]:
        start = plan["starts"][i]
        meta += ["[CHAPTER]", "TIMEBASE=1/24", f"START={start}",
                 f"END={start + plan['lens'][i]}", "title=" + texts[i][1]]
    return "\n".join(meta) + "\n"
