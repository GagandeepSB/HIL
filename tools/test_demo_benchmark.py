import tempfile
import unittest
from pathlib import Path

from tools.demo_benchmark import verify


class TraceChecks(unittest.TestCase):
    def test_tampered_trace(self):
        header = "id,issued_ns,finished_ns,status\n"
        row = "0,10,50,completed\n"
        summary = dict(offered=2, completed=1, failed=0, pending=1, p99_ns=40)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "trace.csv"
            path.write_text(header + row)
            self.assertEqual(len(verify(path, summary, False)), 64)
            for data in ("", row + row, row.replace("50", "51"), row.replace("0,", "3,", 1),
                         row.replace("completed", "lost"), row.replace("50", "1000000001")):
                with self.subTest(data=data), self.assertRaises(ValueError):
                    path.write_text(header + data)
                    verify(path, summary, False)
