"""Independent expected effects for generated RV32 programs and trace mutations."""
import csv
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import unittest

BINARY = Path(sys.argv.pop(1)).resolve()
EXAMPLE = Path(__file__).resolve().parents[2] / "examples/sum.hex"
MASK = 2**32 - 1
BREAK = 0x00100073


def signed(x):
    return x if x < 2**31 else x - 2**32


def immediate(rd, rs, value, func=0, op=0x13):
    return ((value & 4095) << 20) | (rs << 15) | (func << 12) | (rd << 7) | op


def constant(rd, x):
    return [((x + 2048) & 0xfffff000) | (rd << 7) | 0x37, immediate(rd, rd, x)]


class Isa(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def execute(self, words, *options, code=0):
        program = self.root / "program.hex"
        program.write_text("".join(f"{word:08x}\n" for word in words))
        p = subprocess.run([BINARY, program, *options], capture_output=True, text=True, timeout=5)
        self.assertEqual(p.returncode, code, p.stderr)
        self.trace, self.summary = p.stdout, p.stderr
        return list(csv.DictReader(p.stdout.splitlines()))

    def test_alu_oracle(self):
        rng = random.Random(4242)
        operands = [0, 1, 31, 32, 0x80000000, 0x7fffffff, MASK] + [rng.getrandbits(32) for _ in range(64)]
        program, expected = [], []
        for a, b in zip(operands, reversed(operands)):
            program.extend(constant(1, a) + constant(2, b))
            for reg in (True, False):
                rhs = b if reg else ((b & 4095) - 4096 if b & 2048 else b & 4095) & MASK
                shift = rhs % 32
                results = {0: a + rhs, 1: a << shift, 2: signed(a) < signed(rhs),
                           3: a < rhs, 4: a ^ rhs, 5: a >> shift, 6: a | rhs, 7: a & rhs,
                           0x40005: signed(a) >> shift}
                if reg:
                    results[0x40000] = a - rhs
                for func, result in results.items():
                    field = 2 if reg else shift if func & 7 in (1, 5) else rhs
                    program.append(immediate(3, 1, field, func, 0x33 if reg else 0x13))
                    expected.append((len(program) - 1, result & MASK))
                    # Observe the committed value via a dependent instruction.
                    program.append(immediate(4, 3, 0))
        rows = self.execute(program + [BREAK])
        self.assertEqual(len(rows), len(program) + 1)
        self.assertEqual(len(expected), 71 * 19)
        for index, value in expected:
            self.assertEqual(int(rows[index]["result"]), value, f"step {index} word {program[index]:08x}")
            self.assertEqual(int(rows[index]["rd"]), 3)
            self.assertEqual(int(rows[index + 1]["result"]), value, f"x3 writeback at {index}")

    def test_branches(self):
        for func, taken in [(0, False), (1, True), (4, True), (5, False), (6, False), (7, True)]:
            for a, b, outcome in [(1, 0, taken), (0, 0, func in (0, 5, 7))]:
                branch = (b << 20) | (a << 15) | (func << 12) | 0x463
                rows = self.execute([immediate(1, 0, -1), branch, immediate(2, 0, 5), BREAK])
                self.assertEqual(int(rows[1]["next_pc"]), 12 if outcome else 8)
        rows = self.execute([0x008000ef, 0, 0x00001117, immediate(3, 1, 13, op=0x67), BREAK])
        self.assertEqual([int(r["result"]) for r in rows], [4, 4104, 16, 0])
        self.assertEqual(rows[2]["next_pc"], "16")

    def test_signed_offsets_and_address_limits(self):
        # Jump backwards by four bytes after a forward jump. Limit prevents an infinite loop.
        rows = self.execute([0x0080006f, BREAK, 0xffdff06f], "--limit", "3")
        self.assertEqual([int(row["pc"]) for row in rows], [0, 8, 4])
        # x1 = 4096, store word at x1-4 and read its top byte at x1-1.
        rows = self.execute([0x000010b7, immediate(2, 0, -1), 0xfe20ae23,
                             immediate(3, 1, -1, 4, 3), BREAK])
        self.assertEqual((rows[2]["address"], rows[3]["result"]), ("4092", "255"))

    def test_memory(self):
        # SW, overlapping SB/SH, then all signed and unsigned load forms.
        program = constant(1, 0x8000ff80) + [0x00102023, 0x00100223, 0x00101323]
        program += [immediate(2, 0, offset, func, 3) for offset, func in
                    [(0, 0), (0, 1), (0, 2), (0, 4), (0, 5), (4, 2)]]
        rows = self.execute(program + [BREAK])
        self.assertEqual([int(r["result"]) for r in rows[5:-1]],
                         [0xffffff80, 0xffffff80, 0x8000ff80, 128, 65408, 0xff800080])
        self.assertIn("misses=1 ", self.summary)
        # Two adjacent cache lines, each accessed twice, including the boundary.
        self.execute([immediate(1, 0, addr, 4, 3) for addr in [0, 15, 16, 31]] + [BREAK])
        self.assertIn("retired=4 cycles=44 misses=2 ", self.summary)
        self.execute([immediate(1, 0, 9), 0x00102023, 0x10002003, 0x00002003, BREAK])
        self.assertIn("misses=3", self.summary)

    def test_predictor(self):
        # Two different PCs, both taken. A single shared bit misses only once.
        self.execute([0x00000463, 0, 0x00000463, 0, BREAK])
        self.assertIn("retired=2 cycles=8 misses=0 mispredictions=2 ", self.summary)
        # PCs 0 and 64 alias in the specified 16-entry predictor.
        self.execute([0x04000063] + [0] * 15 + [0x00000463, 0, BREAK])
        self.assertIn("retired=2 cycles=5 misses=0 mispredictions=1 ", self.summary)

    def test_pipeline(self):
        def schedule(program, mode, cycles, data=0, redirects=0, penalty=0):
            self.execute(program + [BREAK])
            reference = self.trace
            self.execute(program + [BREAK], "--pipeline", mode, "--miss-penalty", str(penalty))
            self.assertEqual(self.trace, reference)
            self.assertIn(f" cycles={cycles} ", self.summary)
            self.assertIn(f"data_stalls={data} redirect_stalls={redirects}\n", self.summary)

        dep = [immediate(1, 0, 1), immediate(2, 1, 1), immediate(3, 2, 1)]
        schedule(dep, "forwarding", 7)
        schedule(dep, "interlocked", 11, data=4)
        # Both ALU inputs, store data and branch predicates must wait for a load.
        for consumer in (immediate(2, 1, 1), 0x00100133, 0x00102023, 0x00101263):
            schedule([0x00002083, consumer], "forwarding", 27, data=1, penalty=20)
        schedule([0x00002083, immediate(3, 0, 1), immediate(2, 1, 0)], "forwarding", 7)
        schedule([0x00002003, immediate(1, 0, 1)], "interlocked", 6)
        for control in (0x0040006f, 0x00000263, 0x00400067):
            schedule([control], "forwarding", 5)
            schedule([control, immediate(1, 0, 2)], "forwarding", 8, redirects=2)
        self.execute([BREAK], "--pipeline", "bogus", code=1)

    def test_traps(self):
        for invalid in [0xffffffff, 0x02001013, 0x02005013, 0x02000033, 0x40001033,
                        0x2063, 0x1067, 0x3003, 0x6003, 0x4023]:
            row = self.execute([invalid], code=2)[0]
            self.assertEqual(row["trap"], "illegal", hex(invalid))
        for word, trap in [(0x73, "ecall"),
                           (0x00202003, "load-align"), (0x00002123, "store-align"),
                           (0xffc02003, "load-access"), (0xfe002e23, "store-access"),
                           (0x002000ef, "instruction-align"), (0x163, "instruction-align")]:
            row = self.execute([word], code=2)[0]
            self.assertEqual((row["trap"], row["next_pc"], row["rd"], row["memory"]), (trap, "0", "0", "-"))
        rows = self.execute([0x1163, 0x00100013, 0x00000093], code=2)
        self.assertEqual(rows[-1]["trap"], "fetch-access")
        self.assertEqual(rows[2]["result"], "0")
        self.assertEqual(len(self.execute([0x6f], "--limit", "7", code=2)), 7)
        self.execute([], code=1)

    def test_trace_checker(self):
        program = [int(word, 16) for word in EXAMPLE.read_text().split()]
        rows = self.execute(program)
        self.assertEqual(rows[-2]["result"], "10")
        self.assertIn("retired=16 cycles=42 misses=1 mispredictions=2", self.summary)
        # Derive all architectural effects by hand from the sum program. Never
        # use simulator output to construct the trace passed to --check.
        lines = ["pc,instruction,next_pc,rd,result,memory,address,bytes,data,trap",
                 "0,4194451,4,1,4,-,0,0,0,-", "4,275,8,2,0,-,0,0,0,-"]
        for remaining, total in [(3, 4), (2, 7), (1, 9), (0, 10)]:
            lines.extend([f"8,1114419,12,2,{total},-,0,0,0,-",
                          f"12,4293951635,16,1,{remaining},-,0,0,0,-",
                          f"16,4261453027,{8 if remaining else 20},0,0,-,0,0,0,-"])
        lines.extend(["20,2105379,24,0,0,W,0,4,10,-", "24,8579,28,3,10,R,0,4,10,-",
                      "28,1048691,28,0,0,-,0,0,0,breakpoint"])
        expected = "\n".join(lines) + "\n"
        self.assertEqual(self.trace, expected)
        path = self.root / "dut.csv"
        path.write_text(expected)
        self.execute(program, "--check", path, "--miss-penalty", "0")
        self.assertEqual(self.trace, expected)
        self.assertIn("cycles=22 ", self.summary)
        lines = expected.splitlines(keepends=True)
        for altered in [lines[:-1], lines + lines[-1:], lines[:4] + lines[5:]]:
            path.write_text("".join(altered))
            self.execute(program, "--check", path, code=2)
        for index, field in [(3, 4), (5, 2), (15, 8), (16, 3), (17, 9)]:
            changed = lines.copy()
            parts = lines[index].split(",")
            parts[field] = "999"
            changed[index] = ",".join(parts)
            path.write_text("".join(changed))
            self.execute(program, "--check", path, code=2)
            self.assertIn(f"mismatch after {index - 1} retired", self.summary)


if __name__ == "__main__":
    unittest.main()
