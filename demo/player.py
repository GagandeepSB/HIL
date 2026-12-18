"""Build the ready-to-open film edition of the demo from recorded data."""
import json
from pathlib import Path

from demo.__main__ import HERE, examples


def render():
    film = HERE / "film"
    data = dict(cases=examples(), benchmark=json.loads((film / "benchmark.json").read_text()),
                chapters=json.loads((film / "chapters.json").read_text()),
                subtitles=(film / "one-bit.vtt").read_text(encoding="utf-8"),
                pins=json.loads((film / "pins.json").read_text()))
    page = (HERE / "explorer.html.in").read_text(encoding="utf-8")
    lab = (HERE / "player.html.in").read_text(encoding="utf-8")
    page = page.replace("data:image/svg+xml;base64,@IMAGE@", "signals.svg")
    page = page[:page.index("<header>")] + lab + page[page.index("<section>"):]
    page = page.replace("TRANSACTION MODEL", "RECORDED RUN · TRANSACTION MODEL")
    # Load data before the player and the domain controls.
    return page.replace("const report=@DATA@;", "").replace(
        "<body>", "<body><script>const report=" + json.dumps(data, separators=(",", ":")).replace(
            "<", r"\u003c") + ";</script>", 1)


if __name__ == "__main__":
    (HERE / "index.html").write_text(render(), encoding="utf-8")
