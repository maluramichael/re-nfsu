"""Spots with a roll angle above 45 degrees in the log of an autopilot run (#3994), each with event and video time.

    uv run --no-project python -I tools/roll_spots.py [<log>]     without a log: the newest of .local/video and .local/autopilot

Exit 1 when there are any.
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from machine import REPO


def main() -> int:
    logs = [Path(sys.argv[1])] if len(sys.argv) > 1 else sorted(
        [log for folder in ("video", "autopilot") for log in (REPO / ".local" / folder).glob("run-*.log")],
        key=lambda log: log.stat().st_mtime)
    if not logs:
        sys.exit("no log found")
    spots = re.findall(r"Rolle: (Event.*)$", logs[-1].read_text(encoding="utf-8", errors="replace"), re.M)
    print(logs[-1], *spots, f"{len(spots)} Stellen über 45 Grad", sep="\n")
    return int(bool(spots))


if __name__ == "__main__":
    sys.exit(main())
