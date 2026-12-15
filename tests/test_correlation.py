import tempfile
import unittest
from pathlib import Path
from src.correlation import score


class Correlation(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.sim, self.ref = (Path(tmp.name) / name for name in ("sim", "ref"))
        self.header = "id,issued_ns,finished_ns,status\n"
        self.sim.write_text(self.header + "3,20,50,completed\n1,0,20,completed\n2,10,30,completed\n")
        self.rows = "1,0,16,completed\n2,10,28,completed\n3,20,40,completed\n"
        self.ref.write_text(self.header + self.rows)

    def test_independent_holdout(self):
        result = score(self.sim, self.ref, 3, 1)
        self.assertEqual(result["fitted_bias_ns"], 4)
        self.assertEqual(result["raw_mae_ns"], 6)
        self.assertEqual(result["mae_ns"], 4)
        self.assertEqual(result["worst_ns"], 6)

    def test_lost_work(self):
        self.ref.write_text(self.header + self.rows.replace("40,completed", "40,lost"))
        self.assertEqual(score(self.sim, self.ref, 3)["status_mismatches"], 1)

    def test_bad_evidence(self):
        for bad in ("", "1,0,16,completed\n", self.rows.replace("3,20", "2,20"),
                    self.rows.replace("3,20", "3,21"), self.rows.replace("40", "19"),
                    self.rows.replace("completed", "ok"), self.rows.replace("completed", "lost")):
            self.ref.write_text(self.header + bad)
            with self.assertRaises(ValueError):
                score(self.sim, self.ref, 3)
