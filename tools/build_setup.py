"""Builds engine, launcher and setup with a version number and runs the tests that need no game data (Windows).

    uv run --no-project python -I tools/build_setup.py [--version 0.3.0] [--full] [--portable]

The same steps as in .github/workflows/build.yml, so the setup is the same here and on GitHub. Without --version the
last one stays in the CMake cache; the workflow always gives one (tag or "dev-<commit>"). --full runs the tests with the
game data too. Without game data the test program gets an empty folder: cases that need the data are skipped. --portable also packs
.local/bin/re-nfsu-<version>-portable.zip, the files of the setup to unpack, the same bytes on every run.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build
import machine
from machine import REPO, run

# What the setup installs (setup/CMakeLists.txt): file in the repo and its name in the portable zip.
PORTABLE = ((".local/bin/nfsu.exe", "nfsu.exe"), (".local/bin/re-nfsu-launcher.exe", "re-nfsu-launcher.exe"),
            ("LICENSE", "LICENSE.txt"), ("NOTICE", "NOTICE.txt"),
            ("THIRD_PARTY.md", "THIRD_PARTY.txt"))
PORTABLE_README = """re-nfsu (portable)

re-nfsu is a new engine for Need for Speed Underground (PC, 2003). It needs your own copy of the game, which is not
in this zip, and does not change it.

Extract this folder anywhere you can write to, not into the folder of the game and not into Program Files. Start
re-nfsu-launcher.exe and choose the folder of your copy of the game there.

Settings and saves stay in this folder. To remove it, delete the folder.
"""


def portable(version: str, repo: Path = REPO) -> Path:
    """The files of the setup as a zip to unpack. Fixed order and time stamps: two runs give the same bytes."""
    missing = [source for source, _ in PORTABLE if not (repo / source).is_file()]
    if missing:
        sys.exit(f"portable zip: missing {', '.join(missing)}")
    files = [(name, (repo / source).read_bytes()) for source, name in PORTABLE]
    files.append(("README.txt", PORTABLE_README.replace("\n", "\r\n").encode()))
    archive = repo / f".local/bin/re-nfsu-{version}-portable.zip"
    archive.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(archive, "w") as out:
        for name, data in files:
            info = zipfile.ZipInfo(f"re-nfsu/{name}", date_time=(1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 0  # else it differs between Windows and the rest
            out.writestr(info, data)
    return archive


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--version")
    p.add_argument("--full", action="store_true")
    p.add_argument("--portable", action="store_true")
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
    if o.portable:
        print(f"portable: {portable(o.version or 'dev')}")
    print(f"setup {o.version or '(version from the CMake cache)'}: {setup}")
    print(f"SHA256 {hashlib.sha256(setup.read_bytes()).hexdigest()}")


if __name__ == "__main__":
    main()
