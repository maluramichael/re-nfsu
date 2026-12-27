"""Takes the same scenes with Direct3D 9 and OpenGL (Windows build) and OpenGL on Linux (build in WSL) and compares the
pictures.

    uv run --no-project --with pillow --with numpy python -I tools/compare_renderers.py
        [--only a,b] [--before <folder>] [--accept] [--times]

Runs on Windows, needs the game data, tools/build.py and, in WSL, tools/build-linux.sh with xvfb.

Without options: OpenGL on both systems against Direct3D 9, every scene has to stay below its two limits in compare_renderers.txt.
--before <folder>  also every renderer against its own pictures of an earlier run: the check for a change that only
                   moves code. Two runs of the same build differ in small spots of the races, up to 165 pixels by at
                   most 14 of 255, with both renderers. The cause is not known.
--accept           writes the measured values plus a margin into compare_renderers.txt. Look at the pictures first.
--times            frame times of both renderers of the Windows build in one race, best of three runs.

Two values per scene. "far": share of the pixels where one colour channel differs by more than 24 of 255 (as in
tools/oracle_compare.py of the playbook), finds wrong shapes. "mean": mean difference of the channel that differs most,
finds a shade that is slightly off everywhere. Pictures and difference pictures stay below ~/.claude/screenshots/<project>/renderers/<time>/.
"""
from __future__ import annotations

import argparse
import os
import re
import shlex
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO

SCENES = Path(__file__).with_suffix(".txt")
FIXED = ["-res", "1280x960", "-fixed-dt", "0.0333", "-mute", "-language", "English"]
FAR = 24          # a channel further apart than this counts
NOISE = (300, 16)  # --before: so many pixels may differ, by at most so much
MARGIN = (1.25, 1.02)  # of --accept, far and mean; two runs hardly differ
PARALLEL = 8      # runs at the same time
LIMIT_S = 600     # per picture, llvmpipe draws on the processor
RENDERERS = ("d3d9", "opengl", "gl")  # gl: OpenGL on Linux
WSL = ["wsl.exe", "-d", os.environ.get("NFSU_WSL", "Ubuntu-24.04"), "--"]
TIMED = ["-mode", "race", "-track", "1003", "-autodrive", "-quit", "15"]


def read_scenes(text: str) -> dict[str, tuple[float, float, list[str]]]:
    scenes = {}
    for line in text.splitlines():
        if line.strip() and not line.startswith("#"):
            name, far, mean, args = (part.strip() for part in line.split("|"))
            scenes[name] = (float(far), float(mean), shlex.split(args))
    return scenes


def with_limits(text: str, limits: dict[str, tuple[float, float]]) -> str:
    def line(old: str) -> str:
        parts = old.split("|")
        name = parts[0].strip()
        if len(parts) != 4 or name not in limits:
            return old
        return f"{parts[0]}| {limits[name][0]:5.2f} | {limits[name][1]:5.2f} |{parts[3]}"
    return "\n".join(line(old) for old in text.split("\n"))


def measure(a, b):
    """Share of far pixels in percent, mean difference, and the difference picture (four times as bright)."""
    import numpy
    from PIL import Image
    if a.shape != b.shape:
        raise SystemExit(f"pictures of different size: {a.shape} and {b.shape}")
    apart = numpy.abs(a.astype(int) - b.astype(int))
    most = apart.max(axis=2)
    return 100.0 * float((most > FAR).mean()), float(most.mean()), Image.fromarray((apart * 4).clip(0, 255).astype("uint8"))


def changed(a, b) -> tuple[int, int]:
    """Number of pixels that differ at all, and the largest difference of a channel."""
    import numpy
    if a.shape != b.shape:
        return a.shape[0] * a.shape[1], 255
    apart = numpy.abs(a.astype(int) - b.astype(int)).max(axis=2)
    return int((apart > 0).sum()), int(apart.max())


def in_wsl(path: Path) -> str:
    return f"/mnt/{path.drive[0].lower()}{path.as_posix()[2:]}"


def start(renderer: str, args: list[str], home: Path, extra: dict[str, str] | None = None) -> None:
    """One hidden run with an empty career, so that every run starts the same."""
    args = ["-career", str(home / "career.txt"), *FIXED, *args]
    data = machine.game_folder()
    if renderer != "gl":
        exe = REPO / ".local/bin/nfsu.exe"
        command = [str(exe), "-data", str(data), "-renderer", renderer, *args]
        env = {**os.environ, "NFSU_BACKGROUND": "1", **(extra or {})}
    else:
        exe = REPO / ".local/build-linux/app/nfsu"
        args = [in_wsl(Path(a)) if re.match(r"[A-Za-z]:[\\/]", a) else a for a in args]
        command = [*WSL, "env", f"HOME={in_wsl(home)}", "NFSU_BACKGROUND=1", "SDL_AUDIODRIVER=dummy",
                   "LIBGL_ALWAYS_SOFTWARE=1", "LP_NUM_THREADS=4",
                   "xvfb-run", "-a", in_wsl(exe), "-data", in_wsl(data), *args]
        env = dict(os.environ)
    if not exe.is_file():
        raise SystemExit(f"not there: {exe}")
    subprocess.run(command, cwd=exe.parent, env=env, timeout=LIMIT_S, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)


def check_opengl_starts() -> None:
    """A renderer that cannot start gives way to Direct3D 9, and then the pictures would be the same for no reason."""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home:
        start("opengl", ["-mode", "menu", "-quit", "1"], Path(home))
    if "Renderer: opengl" not in (REPO / ".local/bin/nfsu.log").read_text(encoding="utf-8", errors="replace"):
        raise SystemExit("OpenGL does not start on this computer, see .local/bin/nfsu.log")


def take(scenes, folder: Path) -> None:
    def one(name: str, renderer: str) -> None:
        picture = folder / f"{name}-{renderer}.bmp"
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home:
            start(renderer, [*scenes[name][2], "-shot", str(picture)], Path(home))
        if not picture.is_file():
            raise SystemExit(f"{name}: no picture from {renderer}")

    with ThreadPoolExecutor(PARALLEL) as pool:
        for run in [pool.submit(one, name, renderer) for renderer in RENDERERS for name in scenes]:
            run.result()


def load(path: Path):
    import numpy
    from PIL import Image
    with Image.open(path) as picture:
        return numpy.asarray(picture.convert("RGB"))


def times(renderer: str) -> None:
    log, best = REPO / ".local/bin/nfsu.log", None
    for _ in range(3):
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as home:
            start(renderer, TIMED, Path(home), {"NFSU_GL_PROFILE": "1"})
        found = re.findall(r"Frame profile: .*?draw ([\d.]+)/.*", log.read_text(encoding="utf-8", errors="replace"))
        lines = re.findall(r"Frame profile: .*", log.read_text(encoding="utf-8", errors="replace"))
        if not found:
            raise SystemExit(f"no frame profile in {log}")
        print(lines[-1])
        best = min(best or 1e9, float(found[-1]))
    print(f"{renderer}: best median of drawing {best:.3f} ms")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--only", default="")
    parser.add_argument("--before", type=Path)
    parser.add_argument("--accept", action="store_true")
    parser.add_argument("--times", action="store_true")
    options = parser.parse_args()
    if not machine.WINDOWS:
        raise SystemExit("needs Windows with WSL")
    check_opengl_starts()
    if options.times:
        for renderer in RENDERERS[:2]:
            times(renderer)
        return 0
    text = SCENES.read_text(encoding="utf-8")
    scenes = read_scenes(text)
    only = [name for name in options.only.split(",") if name]
    if unknown := set(only) - set(scenes):
        raise SystemExit(f"not in {SCENES.name}: {', '.join(sorted(unknown))}")
    scenes = {name: scene for name, scene in scenes.items() if not only or name in only}

    folder = (Path.home() / ".claude/screenshots" / machine.main_worktree().name / "renderers" /
              time.strftime("%Y%m%d-%H%M%S"))
    folder.mkdir(parents=True)
    print(f"pictures: {folder}")
    take(scenes, folder)

    bad, measured = 0, {}
    for name, (far_limit, mean_limit, _) in scenes.items():
        now = {renderer: load(folder / f"{name}-{renderer}.bmp") for renderer in RENDERERS}
        for renderer in RENDERERS[1:]:
            far, mean, difference = measure(now["d3d9"], now[renderer])
            measured[name] = tuple(max(pair) for pair in zip(measured.get(name, (0, 0)), (far, mean)))
            difference.save(folder / f"{name}-{renderer}-difference.png")
            over = (far > far_limit or mean > mean_limit) and not options.accept
            bad += over
            print(f"{name:11} {renderer} against d3d9: far {far:.2f} % (limit {far_limit:.2f}), mean {mean:.2f} "
                  f"(limit {mean_limit:.2f}){'  TOO FAR' if over else ''}")
        for renderer in RENDERERS if options.before else ():
            earlier = options.before / f"{name}-{renderer}.bmp"
            if not earlier.is_file():
                continue
            old = load(earlier)
            pixels, most = changed(now[renderer], old)
            other = pixels > NOISE[0] or most > NOISE[1]
            bad += other
            print(f"{name:11} {renderer} against before: {pixels} pixels differ, by at most {most}{'  CHANGED' if other else ''}")
    if options.accept:
        limits = {name: (far * MARGIN[0] + 0.05, mean * MARGIN[1]) for name, (far, mean) in measured.items()}
        SCENES.write_bytes(with_limits(text, limits).encode())
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
