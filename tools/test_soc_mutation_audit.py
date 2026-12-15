"""Exercise crash rejection without generating a system core dump."""
import signal
import subprocess
import unittest

from tools.soc_mutation_audit import require_assertion


class AssertionExit(unittest.TestCase):
    diagnostic = "std::runtime_error: actual == expected\n"

    def check_result(self, code, stderr):
        result = subprocess.CompletedProcess(["probe"], code, stderr=stderr)
        require_assertion(result, "probe", "actual == expected")

    def test_graceful_failure(self):
        self.check_result(1, self.diagnostic)

    def test_wrong_exit_even_with_matching_message(self):
        for code in (0, 2, -signal.SIGABRT, -signal.SIGSEGV, 134):
            with self.subTest(code=code), self.assertRaises(RuntimeError):
                self.check_result(code, self.diagnostic)

    def test_wrong_diagnostic(self):
        for message in ("", "std::runtime_error: other\n", "actual == expected",
                        "std::runtime_error: other\nactual == expected\n"):
            with self.subTest(message=message), self.assertRaises(RuntimeError):
                self.check_result(1, message)
