"""Starts a freshly built nfsu right at the spot it is about, without menu and intro. The spots are in tools/try.txt, one
line per new feature. Without a name you get the list.

    uv run --no-project python -I tools/try.py                  list, then type a number or a name
    uv run --no-project python -I tools/try.py sprung           starts it, with real mouse and keyboard
    uv run --no-project python -I tools/try.py sprung --shot    unseen: a picture to .local/shots after some seconds, then ends
    uv run --no-project python -I tools/try.py alle --shot      every spot in turn, one picture each
    uv run --no-project python -I tools/try.py zuschauen [--from 3 --to 6] [--speed 4]
                                       the autopilot drives the events in a tile, without focus and sound (needs snapshots
                                       from tools/autopilot.py, Esc or X ends it)

--card 3751 also puts the pictures into ~/.claude/screenshots/re-nfsu/<card>/. --bin <folder of the program>.
"""
from __future__ import annotations

import argparse
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import PROGRAM, REPO

SHOT_LIMIT_S = 120


def spots() -> dict[str, tuple[str, list[str]]]:
    """Name to description and switches."""
    found = {}
    for line in (REPO / "tools/try.txt").read_text(encoding="utf-8").splitlines():
        if line.strip() and not line.startswith("#"):
            name, text, switches = line.split("|")
            found[name] = (text, shlex.split(switches))
    return found


def choose(known: dict) -> str:
    for number, (name, (text, _)) in enumerate(known.items(), 1):
        print(f"{number}  {name:<8} {text}")
    print("   alle      jede Stelle der Reihe nach (mit --shot unsichtbar)")
    print("   zuschauen der Autopilot als Kachel")
    pick = input("Nummer oder Name: ").strip()
    return list(known)[int(pick) - 1] if pick.isdigit() and 0 < int(pick) <= len(known) else pick


def shoot(name: str, command: list[str], card: str) -> None:
    picture = REPO / f".local/shots/try-{name}.bmp"
    picture.parent.mkdir(parents=True, exist_ok=True)
    picture.unlink(missing_ok=True)
    command = [*command, "-mute", "-shot", str(picture), "-shot-at", "8"]
    try:
        code = subprocess.run(command, cwd=Path(command[0]).parent, timeout=SHOT_LIMIT_S, **machine.minimised(2)).returncode
    except subprocess.TimeoutExpired:
        sys.exit(f"try: {name} stopped after {SHOT_LIMIT_S} s")
    if not picture.is_file():
        sys.exit(f"try: {name} without a picture (exit {code}), log {Path(command[0]).parent / 'nfsu.log'}")
    print(f"Bild: {picture} (Exit {code})")
    if card:
        keep = Path.home() / ".claude/screenshots/re-nfsu" / card
        keep.mkdir(parents=True, exist_ok=True)
        shutil.copy2(picture, keep)


def watch(command: list[str], first: int, last: int, speed: str) -> list[str]:
    """Works on a copy of the snapshots, so the profiles of tools/autopilot.py stay as they are."""
    source = REPO / ".local/autopilot/profiles/snapshots"
    if not (source / f"before-{first}.txt").is_file():
        sys.exit(f"no snapshot before event {first}, first run tools/autopilot.py up to there")
    profiles = REPO / ".local/try/profiles"
    shutil.rmtree(profiles, ignore_errors=True)
    shutil.copytree(source, profiles / "snapshots")
    return [*command, "-showcase", "-showcase-speed", speed, "-profiles", str(profiles), "-autopilot-from", str(first),
            *(["-autopilot-to", str(last)] if last else [])]


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("name", nargs="?")
    p.add_argument("--shot", action="store_true")
    p.add_argument("--from", dest="first", type=int, default=1, metavar="EVENT")
    p.add_argument("--to", type=int, default=0, metavar="EVENT")
    p.add_argument("--speed", default="4")
    p.add_argument("--card", default="")
    p.add_argument("--bin", type=Path, metavar="FOLDER")
    o = p.parse_args()
    known = spots()
    name = o.name or choose(known)
    if name not in (*known, "alle", "zuschauen"):
        sys.exit(f"try: '{name}' is not a spot in tools/try.txt")
    program = o.bin.resolve() / PROGRAM.name if o.bin else PROGRAM
    if not program.is_file():
        sys.exit(f"{program} is missing, build first: tools/build.py")
    command = [str(program), "-data", str(machine.game_folder())]
    if name == "zuschauen":
        subprocess.Popen(watch(command, o.first, o.to, o.speed), cwd=program.parent)
        return
    for spot in known if name == "alle" else [name]:
        start = [*command, "-skipintro", *known[spot][1]]
        if o.shot:
            shoot(spot, start, o.card)
        else:
            subprocess.Popen(start, cwd=program.parent)


if __name__ == "__main__":
    main()
