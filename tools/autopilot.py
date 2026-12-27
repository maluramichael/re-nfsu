"""The autopilot plays the career in one run from program start to the credits (docs/durchspielen.md).

    uv run --no-project python -I tools/autopilot.py                       full run with a fresh profile
    uv run --no-project python -I tools/autopilot.py --to 8                until event 8 is won
    uv run --no-project python -I tools/autopilot.py --from 23 [--to 30]   from event 23 with the snapshot of the last run
                                                                           (also NFSU_PLAY_FROM and NFSU_PLAY_TO)
    uv run --no-project python -I tools/autopilot.py --record <folder> --to 7
                                       as a video, 1920x1080 with sound but no music, in real time (needs ffmpeg in the
                                       PATH), next to it a .txt with commit, duration and helps

Windows, macOS and Linux. Run it before a push; it needs the game data, so it does not run on GitHub. No visible
window, no focus, no sound. Build first (tools/build.ps1, build-mac.sh or build-linux.sh). Log and profile are in
.local/autopilot/, with --record in .local/video/. With --record the game and ffmpeg may use 4096 MB each
(NFSU_TEST_MEM_MB changes it; x264 fails with 1536 MB).

Exit 0: goal reached with no help except the over-car. Otherwise 1 (check), 2 (stuck), 124 (time limit).
"""
import argparse
import csv
import os
import re
import shutil
import subprocess
import sys
import time
from datetime import datetime, timedelta
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
PROGRAM = {"win32": ".local/bin/nfsu.exe", "darwin": ".local/build-mac/app/nfsu"}.get(
    sys.platform, ".local/build-linux/app/nfsu")
CHECK_S = 30  # between two looks at the time limit and the screen saver


def problems(result: str, part: bool) -> list[str]:
    """What the result line of the engine lacks. A part run does not have to reach finale and credits."""
    found = []
    if not re.search(r"Hilfen: 0 \(keine\)|Hilfen: 1 \(Über-Auto [^)]*\)", result):
        found.append("andere Hilfen als das Über-Auto")
    if not part:
        found += [f"{goal} nicht erreicht" for goal in ("Finale", "Abspann") if f"{goal} ja" not in result]
    return found


def game_folder() -> Path:
    """.local/game here or in the main work tree, else NFSU_GAME_DIR, else ~/Games/nfsu like the build scripts."""
    git = subprocess.run(["git", "-C", REPO, "rev-parse", "--path-format=absolute", "--git-common-dir"],
                         capture_output=True, encoding="utf-8")
    main = Path(git.stdout.strip()).parent if git.returncode == 0 else REPO
    places = [REPO / ".local/game", main / ".local/game",
              Path(os.environ.get("NFSU_GAME_DIR") or Path.home() / "Games/nfsu")]
    for place in places:
        if place.is_dir():
            return place
    sys.exit("no game data, looked in: " + ", ".join(map(str, places)))


class Awake:
    """Keeps screen saver and sleep away while the game runs.

    Windows hands out no Direct3D 9 device while the screen saver runs, not even for a run without a picture. Ending
    *.scr again and again is what works. Turning it off with SystemParametersInfo (not saved) fails in some
    environments (error 329, cause unknown), so nothing relies on it. A Mac would go to sleep during a long run.
    """

    def __init__(self, pid: int):
        self.was_on = False
        if sys.platform == "win32":
            import winreg
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Control Panel\Desktop") as key:
                try:
                    self.was_on = winreg.QueryValueEx(key, "ScreenSaveActive")[0] == "1"
                except FileNotFoundError:
                    pass
        elif sys.platform == "darwin":
            subprocess.Popen(["caffeinate", "-dims", "-w", str(pid)])  # ends with the game
        self.keep()

    @staticmethod
    def _saver(on: bool):
        import ctypes
        ctypes.windll.user32.SystemParametersInfoW(0x11, int(on), None, 0)  # SPI_SETSCREENSAVEACTIVE

    @staticmethod
    def _programs() -> set[str]:
        out = subprocess.run(["tasklist", "/fo", "csv", "/nh"], capture_output=True, encoding="oem", errors="replace")
        return {row[0].lower() for row in csv.reader(out.stdout.splitlines()) if row}

    def keep(self):
        if sys.platform != "win32":
            return
        self._saver(False)
        for name in self._programs():
            if name.endswith(".scr"):
                subprocess.run(["taskkill", "/f", "/im", name], capture_output=True)

    def end(self):
        # If ffmpeg still runs, another run is recording and turns the screen saver on again itself.
        if self.was_on and "ffmpeg.exe" not in self._programs():
            self._saver(True)


def play(command: list[str], folder: Path, limit_s: float) -> int | None:
    """Exit code of the game, None after the time limit."""
    env = {**os.environ, "NFSU_BACKGROUND": "1"}
    extra = {}
    if sys.platform == "win32":
        info = subprocess.STARTUPINFO(dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=7)  # minimised, no focus
        extra["startupinfo"] = info
    else:
        env.setdefault("SDL_AUDIODRIVER", "dummy")
    end = time.monotonic() + limit_s
    game = subprocess.Popen(command, cwd=folder, env=env, **extra)
    awake = None
    try:
        awake = Awake(game.pid)
        while True:
            try:
                return game.wait(max(0.0, min(CHECK_S, end - time.monotonic())))
            except subprocess.TimeoutExpired:
                if time.monotonic() >= end:
                    return None
                awake.keep()
    finally:
        if game.poll() is None:
            game.kill()
            game.wait()
        if awake:
            awake.end()


def options(argv: list[str] | None = None) -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--from", dest="start", type=int, default=int(os.environ.get("NFSU_PLAY_FROM") or 0), metavar="EVENT")
    p.add_argument("--to", type=int, default=int(os.environ.get("NFSU_PLAY_TO") or 0), metavar="EVENT")
    p.add_argument("--timeout-minutes", type=float, default=240)
    p.add_argument("--difficulty", type=int, choices=(0, 1, 2), default=1)
    p.add_argument("--overcar", metavar="3,2.2")
    p.add_argument("--game", type=Path, metavar="FOLDER")
    p.add_argument("--bin", type=Path, metavar="FOLDER", help="folder of the program, for example a copy so that you can build meanwhile")
    p.add_argument("--record", type=Path, metavar="FOLDER")
    return p.parse_args(argv)


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", line_buffering=True)
    o = options()
    program = (o.bin.resolve() / Path(PROGRAM).name) if o.bin else REPO / PROGRAM
    if not program.is_file():
        sys.exit(f"{program} is missing, build first (docs/building.md)")
    game = o.game.resolve() if o.game else game_folder()
    work = REPO / (".local/video" if o.record else ".local/autopilot")
    profiles = work / "profiles"
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
    work.mkdir(parents=True, exist_ok=True)
    if o.start:
        snapshot = profiles / f"snapshots/before-{o.start}.txt"
        if not snapshot.is_file():
            sys.exit(f"no snapshot before event {o.start} ({snapshot}): play up to there first")
    elif profiles.exists():
        profiles.rename(work / f"profiles-vor-{stamp}")  # a fresh run keeps the old profile and its snapshots

    command = [str(program), "-data", str(game), "-autopilot", "-difficulty", str(o.difficulty), "-profiles", str(profiles)]
    # Part of the way: the engine makes the snapshot a profile and stops by itself.
    if o.start:
        command += ["-autopilot-from", str(o.start)]
    if o.to:
        command += ["-autopilot-to", str(o.to)]
    video = commit = None
    if o.record:
        commit = subprocess.run(["git", "-C", REPO, "rev-parse", "--short", "HEAD"], capture_output=True, encoding="utf-8",
                                check=True).stdout.strip()
        o.record.mkdir(parents=True, exist_ok=True)
        video = o.record.resolve() / f"{stamp[:8]}-re-nfsu-{commit}.mp4"
        command += ["-showcase-record", str(video), "-showcase-nomusic"]
    else:
        command += ["-turbo", "-mute"]
    if o.overcar:
        command += ["-overcar", o.overcar]

    print(f"Autopilot: {subprocess.list2cmdline(command)} (Zeitlimit {o.timeout_minutes:g} min)")
    begin = time.monotonic()
    code = play(command, program.parent, o.timeout_minutes * 60)
    kept = work / f"run-{stamp}.log"
    shutil.copyfile(program.parent / "nfsu.log", kept)
    lines = kept.read_text(encoding="utf-8", errors="replace").splitlines()
    print(*(line for line in lines if line.startswith("Autopilot: ")), sep="\n")
    print(f"Dauer {timedelta(seconds=int(time.monotonic() - begin))}, Log {kept}")

    if code is None:
        print(f"ABBRUCH: Zeitlimit von {o.timeout_minutes:g} Minuten", *(f"  {line}" for line in lines[-15:]), sep="\n")
        return 124
    result = next((line for line in reversed(lines) if line.startswith("Autopilot: Ergebnis:")), None)
    if code or not result:
        print(f"ABBRUCH: Exit {code}")
        return code or 1
    if found := problems(result, bool(o.start or o.to)):
        print("NICHT BESTANDEN: " + ", ".join(found))
        return 1
    if video:
        seconds = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", video],
                                 capture_output=True, encoding="utf-8", check=True).stdout
        goal = f"bis Event {o.to} gewonnen" if o.to else "bis zum Abspann"
        video.with_suffix(".txt").write_text(
            f"Commit: {commit}\nDauer: {timedelta(seconds=round(float(seconds)))}\nEndpunkt: {goal}\n"
            f"{result.removeprefix('Autopilot: ')}\n", encoding="utf-8")
        print(f"Video: {video}")
    # A part proves nothing about the whole way: --from takes over the save of an earlier run, whose helps are not in
    # the result line of this one.
    if o.start:
        print(f"BESTANDEN (Teilstrecke ab Event {o.start}, Spielstand aus früherem Lauf: kein Nachweis für Weg und Hilfen davor)")
    elif o.to:
        print(f"BESTANDEN (Teilstrecke bis Event {o.to})")
    else:
        print("BESTANDEN")
    return 0


if __name__ == "__main__":
    sys.exit(main())
