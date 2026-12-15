"""Check that specific SoC test oracles catch isolated defects on Linux."""
import json
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory


# Test, header, production expression, replacement, expected assertion fragment.
CASES = [
    ('events', 'events', '> std::tie(other.time, other.order)', '< std::tie(other.time, other.order)', 'q.now() == 9'),
    ('fabric', 'fabric', 'next_ = (index + 1) % queues_.size();', 'next_ = 0;', 'value().id == 3'),
    ('memory', 'memory', 'hit ? t_.hit : t_.miss', 't_.miss', 'ram.access(0,4)'),
    ('system', 'core', 'ready_.at(a), ready_.at(b)', 'Tick(0), Tick(0)', 'core.op(3,1,2,4)'),
    ('coherence', 'system', 'if (peers) {', 'if (false) {', 'ordered.at(1)'),
    ('mesh', 'mesh', 'after(start,12)', 'after(start,2)', '== 17'),
    ('watchdog', 'watchdog', 'now != deadline_', 'false', 'sim.resets() == 0'),
    ('power', 'power', 'slow_ ? 0.4 : 1.0', '1.0', '81.146'),
    ('ras', 'system', 'core.l1.invalidate(r.line);', '', '221149'),
    ('ras', 'system', 'core.l2.invalidate(r.line);', '', '221149'),
]


def require_assertion(result, test, expected):
    # A signal can leave the expected assertion text on stderr before aborting.
    if result.returncode != 1 or not any(
        line.startswith("std::runtime_error: ") and expected in line
        for line in result.stderr.splitlines()
    ):
        raise RuntimeError(f"{test}: expected exit 1 with assertion {expected!r}, "
                           f"got exit {result.returncode}: {result.stderr}")


def run(test, header, original, mutation, expected):
    with TemporaryDirectory() as temp:
        base = Path(temp)
        shutil.copytree("cpp/include/hil/soc", base / "hil/soc")
        path = base / "hil/soc" / (header + ".hpp")
        source = path.read_text()
        if source.count(original) != 1:
            raise ValueError(f"{path}: expected one occurrence of {original}")
        command = ["g++", "-std=c++17", "-DNDEBUG", "-I", temp,
                        f"cpp/tests/soc/{test}.cpp", "-o", base / "test"]
        subprocess.run(command, check=True, timeout=60)
        subprocess.run([base / "test"], check=True, timeout=10)
        path.write_text(source.replace(original, mutation))
        subprocess.run(command, check=True, timeout=60)
        result = subprocess.run([base / "test"], capture_output=True, text=True, timeout=10)
        require_assertion(result, test, expected)
        return dict(test=test, mutated=original, detected_by=expected, exit_code=result.returncode)


if __name__ == "__main__":
    print(json.dumps([run(*case) for case in CASES], indent=2))
