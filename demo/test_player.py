"""Check the committed player against the source fixtures and RTL observations."""
import json
import unittest

from demo.player import HERE, render


class FilmReplay(unittest.TestCase):
    def test_snapshot(self):
        self.assertEqual((HERE / "index.html").read_text(encoding="utf-8"), render())

    def test_waveform(self):
        pins = json.loads((HERE / "film/pins.json").read_text())
        for name, count in (("clean", 2975), ("corrupt", 102)):
            rows = pins[name]
            self.assertEqual([int(r[0]) for r in rows], list(range(count)))
            self.assertEqual([r[3] for r in rows[13:45]], ["0"] * 31 + ["1"])
            self.assertEqual(rows[101][4:], ["00000800", "abcdef07" if name == "clean" else "abcdee07", "f"])
        tx = [r[1] for r in pins["clean"]]
        self.assertEqual(tx[2833:2975:15], list("0111000001"))
