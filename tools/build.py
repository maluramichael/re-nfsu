"""Builds the project and runs the tests.

    uv run --no-project python -I tools/build.py [--no-test] [--version x.y.z] [--game <folder>]

Windows: nfsu.exe, launcher, setup and nfsu_test.exe (Release, Win32, v141_xp) to .local/bin. Needs Visual Studio 2022
with "MSVC v141 x86/x64 (14.16)" and "C++ Windows XP Support for VS 2017 (v141)".
macOS and Linux: tools/build-mac.sh or tools/build-linux.sh.
"""
from __future__ import annotations

import argparse
import os
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_names
import machine
from machine import REPO, run

BUILT = ("app/Release/nfsu.exe", "launcher/Release/re-nfsu-launcher.exe", "setup/Release/re-nfsu-setup.exe",
         "tests/Release/nfsu_test.exe")


def compile_release(build: Path, version: str = "") -> None:
    """The release build (v141_xp, Win32) in a folder of its own; tools/check.py uses it before a push too."""
    configure = [] if (build / "nfsu.sln").is_file() else ["-G", "Visual Studio 17 2022", "-A", "Win32", "-T", "v141_xp"]
    if version:
        configure.append(f"-DNFSU_VERSION={version}")
    if configure:
        run("cmake", "-S", REPO, "-B", build, *configure, failure="CMake configuration failed")
    with machine.build_slot():
        run("cmake", "--build", build, "--config", "Release", "--", "/nologo", "/v:minimal", "/p:XPDeprecationWarning=false",
            failure="build failed")


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--no-test", action="store_true")
    p.add_argument("--version", help="for launcher and setup (Windows); without it the last one stays")
    p.add_argument("--game", type=Path, metavar="FOLDER")
    o = p.parse_args(argv)
    check_names.main()
    game = o.game.resolve() if o.game else machine.game_folder(required=False)
    if not machine.WINDOWS:
        os.environ["NFSU_GAME_DIR"] = str(game)
        script = "build-mac.sh" if sys.platform == "darwin" else "build-linux.sh"
        run("sh", REPO / "tools" / script, *([] if o.no_test else ["-t"]))
        return

    build, bin_ = REPO / ".local/build", REPO / ".local/bin"
    compile_release(build, o.version or "")
    bin_.mkdir(parents=True, exist_ok=True)
    for exe in BUILT:
        shutil.copy2(build / exe, bin_)
    print(f"built to {bin_}: {', '.join(Path(exe).name for exe in BUILT)}")
    if not o.no_test:
        os.environ["NFSU_BACKGROUND"] = "1"  # test windows behind all others, no focus (engine/core/background.h)
        run(bin_ / "nfsu_test.exe", game, failure="nfsu_test failed")


if __name__ == "__main__":
    main()
