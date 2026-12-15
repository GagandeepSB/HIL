"""Seed individual regressions in a disposable tree and require a specific test failure."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


# Keep these narrowly targeted. A build failure, timeout or unrelated failing
# test is an audit error, never evidence that a regression was detected.
CASES = [
    ("load-use-bypass", "rv32", "e.memory == 'R' ? 2 : 1", "1", "FAIL: test_pipeline"),
    ("ignore-domain-errors", "src/lifecycle.py", "if evidence[case.errors] != 0:", "if False:",
     "FAIL: test_all_domains"),
    ("accept-incomplete-work", "src/lifecycle.py", "if evidence[case.completed] != evidence[case.attempted]:",
     "if False:", "FAIL: test_all_domains"),
    ("wrong-add", "rv32", "a - b : a + rhs", "a - b : a - rhs", "FAIL: test_alu_oracle"),
    ("reset-keeps-pc", "rv32", "pc_ = 0;", "/* stale PC */", "reset PC, registers and RAM"),
    ("lost-x3-write", "rv32", "if (e.rd) registers_[e.rd] = e.result;",
     "if (e.rd) { if (e.rd != 3) registers_[e.rd] = e.result; }", "FAIL: test_alu_oracle"),
    ("wrong-cache-line", "rv32", "e.address / 16", "e.address / 32", "FAIL: test_memory"),
    ("shared-predictor", "rv32", "(e.pc / 4) % predictor_.size()", "0", "FAIL: test_predictor"),
    ("wrong-trace-data", "cpu_main", "<< e.data", "<< 0", "FAIL: test_trace_checker"),
    ("unchecked-trace", "cpu_main", "if (actual == expected)", "if (true)", "FAIL: test_trace_checker"),
    ("swapped-pressure", "cpu", "clamp(memory_load", "clamp(fabric_load", "asymmetric pressure"),
    ("double-ipc", "cpu", "return {1 / cpi", "return {2 / cpi", "active IPC"),
    ("wrong-power-command", "domains", '"disable-power-stage", "power-management-ic", 0',
     '"disable-power-stage", "power-management-ic", 1', "critical output contract"),
    ("wrong-link", "domains", '{220, "pcie-gen5-x16"', '{220, "nvlink-fabric"', "FAIL: test_catalog"),
    ("dropped-delivery", "network", "if (!message.dropped) queue_", "if (false) queue_", "delivered message"),
    ("empty-health", "soc_domain", "health.push_back(std::move(result))", "health.emplace_back()", "missing evidence"),
    ("no-phase-pressure", "workload", "pressure.second * weight", "0.0", "phase pressure"),
    ("no-python-output", "main.py", "profile.hardware.write_outputs(_critical_outputs(profile.outputs))",
     "pass", "FAIL: test_bridge_outputs"),
]


def audit(root):
    if len({case[0] for case in CASES}) < 18:
        raise ValueError("Incomplete mutation suite")
    build = root / "build"

    def run(*args, check=True):
        result = subprocess.run(args, cwd=root, text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=300)
        if check and result.returncode:
            raise RuntimeError(result.stdout)
        return result

    def compile_tree():
        run("cmake", "--build", build, "--config", "Release", "--parallel", "4")

    ctest = ("ctest", "--test-dir", build, "-C", "Release", "--output-on-failure", "--no-tests=error")
    python = (sys.executable, "-B", "-m", "unittest", "discover", "-s", "tests")
    run("cmake", "-S", ".", "-B", build, "-DCMAKE_BUILD_TYPE=Release", "-DHIL_REQUIRE_REPLAY_TESTS=ON")
    compile_tree()
    run(*ctest)
    run(*python)
    results = {}
    for name, module, before, after, marker in CASES:
        is_python = module.endswith(".py")
        path = root / (module if is_python else f"cpp/src/{module}.cpp")
        source = path.read_text()
        if source.count(before) != 1:
            raise ValueError(f"{name}: mutation target missing or ambiguous")
        path.write_text(source.replace(before, after))
        try:
            if not is_python:
                compile_tree()
            result = run(*(python if is_python else ctest), check=False)
        finally:
            path.write_text(source)
        if result.returncode == 0:
            status = "survived"
        elif marker in result.stdout:
            status = "detected"
        else:
            status = "unexpected failure"
            print(result.stdout[-2000:], file=sys.stderr)
        print(name, status, file=sys.stderr, flush=True)
        results[name] = status
    print(json.dumps(results, indent=2))
    return int(any(status != "detected" for status in results.values()))


if __name__ == "__main__":
    repo = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as directory:
        temp = Path(directory)
        for folder in ("cpp", "examples", "src", "tests"):
            shutil.copytree(repo / folder, temp / folder, ignore=shutil.ignore_patterns("__pycache__"))
        for filename in ("CMakeLists.txt", "main.py"):
            shutil.copy2(repo / filename, temp / filename)
        sys.exit(audit(temp))
