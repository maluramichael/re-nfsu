"""Builds engine, launcher and setup with a version number and runs the tests that need no game data (Windows).

    uv run --no-project python -I tools/build_setup.py [--version 0.3.0] [--full]

The same steps as in .github/workflows/build.yml, so the setup is the same here and on GitHub. Without --version the
last one stays in the CMake cache; the workflow always gives one (tag or "dev-<commit>"). --full runs the tests with the
game data too. Without game data the test program gets an empty folder: cases that need the data are skipped.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build
import machine
from machine import REPO, run


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--version")
    p.add_argument("--full", action="store_true")
    o = p.parse_args()
    if not machine.WINDOWS:
        sys.exit("the setup is for Windows and is built there")
    build.main(["--no-test", *(["--version", o.version] if o.version else [])])
    setup = REPO / ".local/bin/re-nfsu-setup.exe"
    test = REPO / ".local/bin/nfsu_test.exe"
    os.environ["NFSU_BACKGROUND"] = "1"  # no window in front, no sound, no message box
    empty = REPO / ".local/no-game"
    empty.mkdir(parents=True, exist_ok=True)
    run(test, empty, failure="nfsu_test without game data failed")
    if o.full:
        run(sys.executable, "-I", REPO / "tools/test.py", "--game", machine.game_folder(),
            failure="tests with game data failed")
    print(f"setup {o.version or '(version from the CMake cache)'}: {setup}")
    print(f"SHA256 {hashlib.sha256(setup.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    main()
