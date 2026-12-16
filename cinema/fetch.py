"""Fetch and verify the pinned external assets the film build needs.

Only digests, sizes and credits live in the repository. Run this once to put
the Wikimedia photographs and the Kokoro voice model in ``cinema/assets``.
Every file is checked against ``assets.json`` before it is used.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import shutil
import sys
import urllib.request

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
ASSETS = HERE / "assets"
MANIFEST = HERE / "assets.json"
AGENT = "HIL-documentation/1.0 (https://github.com/GagandeepSB/HIL)"


def manifest() -> dict:
    return json.loads(MANIFEST.read_text(encoding="utf-8"))


def digest(path: Path) -> str:
    hasher = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            hasher.update(block)
    return hasher.hexdigest()


def verify(path: Path, entry: dict) -> bool:
    if not path.exists() or path.stat().st_size != entry["bytes"]:
        return False
    return digest(path) == entry["sha256"]


def fetch(entry: dict, source: Path | None = None) -> Path:
    """Place one asset, reusing an offline copy when ``source`` is given."""
    target = ASSETS / entry["name"]
    if verify(target, entry):
        return target
    target.parent.mkdir(parents=True, exist_ok=True)
    if source is not None:
        candidate = source / Path(entry["name"]).name
        if not candidate.exists():
            raise FileNotFoundError(f"{candidate} is missing from {source}")
        shutil.copyfile(candidate, target)
    else:
        request = urllib.request.Request(entry["url"], headers={"User-Agent": AGENT})
        temporary = target.with_suffix(target.suffix + ".part")
        with urllib.request.urlopen(request, timeout=120) as response:
            with temporary.open("wb") as handle:
                shutil.copyfileobj(response, handle)
        temporary.replace(target)
    if not verify(target, entry):
        target.unlink(missing_ok=True)
        raise ValueError(f"{entry['name']} does not match the pinned digest")
    return target


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, help="directory holding offline copies")
    parser.add_argument("--check", action="store_true", help="report without downloading")
    args = parser.parse_args()
    entries = manifest()["files"]
    missing = [e for e in entries if not verify(ASSETS / e["name"], e)]
    if args.check:
        for entry in missing:
            print(f"missing  {entry['name']}  {entry['license']}  {entry['credit']}")
        print(f"{len(entries) - len(missing)}/{len(entries)} pinned assets verified")
        return 1 if missing else 0
    for entry in entries:
        path = fetch(entry, args.source)
        print(f"ok       {entry['name']}  {path.stat().st_size:>10,} bytes  "
              f"{entry['license']}  {entry['credit']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
