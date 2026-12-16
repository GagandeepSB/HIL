"""Verify the build inputs reproduce the published film timeline."""
import unittest

from cinema import playlist


class PublishedTimeline(unittest.TestCase):
    def test_publication(self):
        film = playlist.HERE.parent / "demo" / "film"
        self.assertEqual(playlist.chapters_json(), (film / "chapters.json").read_text())
        self.assertEqual(playlist.captions(), (film / "one-bit.vtt").read_text())
        self.assertEqual(playlist.timeline()["total"], 9288)
