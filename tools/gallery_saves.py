"""Writes the profiles and save games that docs/images/shots.txt names, for tools/shots.py.

The format is ours (Career::save in engine/game/career.cpp, Profiles in engine/game/profiles.h) and nothing in it comes
from the game files. The game itself changes a save game, so every picture starts with a new one.
"""
from __future__ import annotations

import shutil
from pathlib import Path

VERSION = 1  # kVersion in engine/game/career.cpp
STATUS_WON = "2"  # EventStatus in engine/game/career.h
EVENTS = 256  # places in the "status" line
FINALE = 113  # the event that Career::finished asks for


def checksum(text: str) -> int:
    """FNV-1a, as in engine/game/career.cpp."""
    value = 2166136261
    for byte in text.encode():
        value = (value ^ byte) * 16777619 & 0xFFFFFFFF
    return value


def career(last_won: int, magazines: int = 0) -> str:
    """Save game with the events 0 to last_won won and the first magazines (docs/guide/magazines.md) already shown."""
    status = STATUS_WON * (last_won + 1)
    lines = [f"nfsu-career {VERSION}", "cash 2000", "earned 11500", "spent 9500", "car MIATA", "difficulty 1",
             "bought 000000000", "levels 00000000000", f"status {status:0<{EVENTS}}", "garagemovie 1"]
    if magazines:
        lines.append(f"magazines {(1 << magazines) - 1} 0")
    text = "\n".join(lines) + "\n"
    return f"{text}sum {checksum(text):08x}\n"


# File names relative to the folder of the saves. Race 12 "Cross-town Hustle" is the next one of the career, race 59
# gives the seventh magazine. After the finale CUSTOMIZE RIDE offers every performance level.
FILES = {
    "gallery-career.txt": {"gallery-career.txt": career(last_won=11)},
    "gallery-finished.txt": {"gallery-finished.txt": career(last_won=FINALE)},
    "gallery-magazines.txt": {"gallery-magazines.txt": career(last_won=59, magazines=7)},
    "gallery-profiles": {"gallery-profiles/profiles.txt": "Eddie\nSamantha\n",
                         "gallery-profiles/profile-Eddie.txt": career(last_won=59, magazines=7),
                         "gallery-profiles/profile-Samantha.txt": career(last_won=11)},
}


def write(name: str, folder: Path) -> None:
    """Writes the save game or profile folder name anew. A name without an entry in FILES stays as it is."""
    if name not in FILES:
        return
    if (folder / name).is_dir():
        shutil.rmtree(folder / name)
    for file, text in FILES[name].items():
        path = folder / file
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(text.encode())
