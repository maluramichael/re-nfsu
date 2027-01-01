"""The Linux download: builds re-nfsu-linux-<machine>.tar.gz and starts it on another distribution. Needs Docker.

    uv run --no-project python -I tools/linux_package.py build [--version 0.6.0]
    uv run --no-project python -I tools/linux_package.py try [--image debian:12] [--data <game folder>]

build compiles in the container of tools/linux/Dockerfile (old glibc, SDL2 built in), runs the tests that need no game
data there and packs game, launcher and licences to .local/bin. try unpacks the archive in a fresh container of another
distribution and starts both programs on a virtual screen: without game data the game has to get as far as its renderer
and name the missing file, with --data it draws a race. Pictures and logs end up in .local/linux-try. The same steps run
in .github/workflows/build.yml.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import platform
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO, run

IMAGE = "re-nfsu-linux-build"
BUILD = ".local/build-linux-package"
STAGE = REPO / ".local/linux-package"
TRY = REPO / ".local/linux-try"
FOLDER = "re-nfsu"  # the archive unpacks to this one folder
MACHINE = {"arm64": "aarch64", "aarch64": "aarch64"}.get(platform.machine(), "x86_64")  # Docker builds for its host
ARCHIVE = REPO / f".local/bin/re-nfsu-linux-{MACHINE}.tar.gz"
PROGRAMS = {"app/nfsu": "nfsu", "launcher/re-nfsu-launcher": "re-nfsu-launcher"}
NEWEST_GLIBC = (2, 28)  # what README.txt promises, the glibc of tools/linux/Dockerfile

BUILD_STEPS = f"""
set -eu
cmake -S . -B {BUILD} -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/opt/sdl2 -DNFSU_VERSION="$VERSION" \\
  -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc -Wl,--as-needed"
cmake --build {BUILD} --parallel "$(nproc)"
NFSU_BACKGROUND=1 SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a {BUILD}/tests/nfsu_test /nonexistent
for program in {" ".join(PROGRAMS)}; do
  strip -o ".local/linux-package/{FOLDER}/$(basename "$program")" "{BUILD}/$program"
  objdump -p "{BUILD}/$program" > ".local/linux-package/$(basename "$program").needs"
done
cp /opt/sdl2/LICENSE.txt .local/linux-package/{FOLDER}/SDL2-LICENSE.txt
"""

TRY_STEPS = f"""
set -eu
export DEBIAN_FRONTEND=noninteractive
if command -v apt-get > /dev/null; then
  apt-get -qq update && apt-get -qq install -y --no-install-recommends xvfb xauth libgl1 libgl1-mesa-dri > /dev/null
else
  dnf -q -y install xorg-x11-server-Xvfb xorg-x11-xauth mesa-libGL mesa-dri-drivers > /dev/null
fi
. /etc/os-release && echo "$PRETTY_NAME, $(ldd --version | head -n 1)"
cd /try && tar xzf /archive.tar.gz
status=0
export SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 NFSU_BACKGROUND=1
timeout 60 xvfb-run -a {FOLDER}/re-nfsu-launcher -background -shot /try/launcher.png -quit || status=$?
echo "$status" > launcher.exit
status=0
timeout 300 xvfb-run -a {FOLDER}/nfsu -data /game "$@" -shot /try/game.bmp -shot-at 12 -fixed-dt 0.0333 || status=$?
echo "$status" > game.exit
chown -R "$OWNER" /try
"""


def owner() -> str:
    return "0:0" if machine.WINDOWS else f"{os.getuid()}:{os.getgid()}"


def clean_folder(folder: Path) -> None:
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)


def needs(dump: str) -> tuple[list[str], tuple[int, ...]]:
    """Libraries and the newest glibc that a program asks for, from "objdump -p"."""
    words = dump.split()
    libraries = [after for word, after in zip(words, words[1:]) if word == "NEEDED"]
    versions = [tuple(map(int, word[6:].split("."))) for word in words
                if word.startswith("GLIBC_") and word[6:].replace(".", "").isdigit()]
    return libraries, max(versions, default=(0,))


def build(version: str) -> None:
    clean_folder(STAGE)
    (STAGE / FOLDER).mkdir()
    ARCHIVE.parent.mkdir(parents=True, exist_ok=True)
    run("docker", "build", "-t", IMAGE, REPO / "tools/linux")
    run("docker", "run", "--rm", "--init", "--user", owner(), "-e", "HOME=/tmp", "-e", f"VERSION={version}",
        "-v", f"{REPO}:/src", "-w", "/src", IMAGE, "sh", "-c", BUILD_STEPS, failure="build in the container failed")
    for name in PROGRAMS.values():
        libraries, glibc = needs((STAGE / f"{name}.needs").read_text(encoding="utf-8"))
        print(f"{name}: glibc {'.'.join(map(str, glibc))}, {', '.join(libraries)}")
        if glibc > NEWEST_GLIBC or any("SDL" in lib or "stdc++" in lib for lib in libraries):
            sys.exit(f"{name} needs more than an old system has")
    for source in ("LICENSE", "NOTICE", "THIRD_PARTY.md", "tools/linux/README.txt"):
        shutil.copy(REPO / source, STAGE / FOLDER)

    def plain(entry: tarfile.TarInfo) -> tarfile.TarInfo:
        entry.uid = entry.gid = 0
        entry.uname = entry.gname = ""
        entry.mode = 0o755 if entry.isdir() or Path(entry.name).name in PROGRAMS.values() else 0o644
        return entry

    with tarfile.open(ARCHIVE, "w:gz") as archive:
        archive.add(STAGE / FOLDER, FOLDER, filter=plain)
    print(f"{ARCHIVE}, {ARCHIVE.stat().st_size / 1e6:.1f} MB")
    print(f"SHA256 {hashlib.sha256(ARCHIVE.read_bytes()).hexdigest()}")


def try_problems(folder: Path, with_data: bool) -> list[str]:
    """What is wrong with the two starts whose files lie in folder."""
    def text(name: str) -> str:
        path = folder / name
        return path.read_text(encoding="utf-8", errors="replace") if path.is_file() else ""

    log = text(f"{FOLDER}/nfsu.log")
    game_exit = text("game.exit").strip()
    problems = []
    if text("launcher.exit").strip() != "0" or not (folder / "launcher.png").is_file():
        problems.append("the launcher did not draw its window")
    if "Renderer: opengl" not in log:
        problems.append("the game did not open its renderer")
    if with_data and (game_exit != "0" or not (folder / "game.bmp").is_file()):
        problems.append("the game drew no race")
    if not with_data and (game_exit != "1" or "GLOBAL" not in log.upper()):
        problems.append("the game did not name the missing file")
    return problems


def try_archive(image: str, data: Path | None) -> None:
    if not ARCHIVE.is_file():
        sys.exit(f"no archive at {ARCHIVE}, build it first")
    clean_folder(TRY)
    game = ["-v", f"{data.resolve()}:/game:ro"] if data else []
    mode = ["-mode", "race", "-track", "1001", "-autodrive"] if data else []
    run("docker", "run", "--rm", "--init", "-e", f"OWNER={owner()}", "-v", f"{ARCHIVE}:/archive.tar.gz:ro",
        "-v", f"{TRY}:/try", *game, image, "sh", "-c", TRY_STEPS, "try", *mode, failure=f"{image}: container failed")
    log = TRY / FOLDER / "nfsu.log"
    print(log.read_text(encoding="utf-8", errors="replace") if log.is_file() else "no nfsu.log")
    problems = try_problems(TRY, data is not None)
    if problems:
        sys.exit(f"{image}: " + ", ".join(problems))
    print(f"{image}: launcher and game start")


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = p.add_subparsers(dest="command", required=True)
    b = commands.add_parser("build")
    b.add_argument("--version", help="without it from git, as every build (cmake/Version.cmake)")
    t = commands.add_parser("try")
    t.add_argument("--image", default="debian:12")
    t.add_argument("--data", type=Path)
    o = p.parse_args()
    if o.command == "build":
        # Asked here: the git folder of a work tree is not visible inside the container.
        build(o.version or subprocess.check_output(["cmake", "-P", str(REPO / "cmake/Version.cmake")], text=True).strip())
    else:
        try_archive(o.image, o.data)


if __name__ == "__main__":
    main()
