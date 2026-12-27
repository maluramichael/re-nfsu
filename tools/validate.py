"""Starts nfsu_validate.exe n times in parallel (--shard k/n) and merges the results into one report
(.local/validate/report.html and report.json, docs/module-validation.md). Windows only, it draws with Direct3D 9.

    uv run --no-project python -I tools/validate.py [--jobs 8] [--game <folder>] [--out <folder>]
        [--only files,cars,tracks,scenarios] [--filter <text>] [--size 640x480] [--views 4] [--points 4]

Build first with tools/build.py, it puts nfsu_validate.exe into .local/bin.
"""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO, run

OLD_RESULTS = ("results-*.tsv", "report.*", "nfsu_validate-*.log", "instanz-*.txt", "img/*.png")


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 1))
    p.add_argument("--game", type=Path, metavar="FOLDER")
    p.add_argument("--out", type=Path, default=REPO / ".local/validate", metavar="FOLDER")
    passed_on = ("only", "filter", "size", "views", "points")
    for name in passed_on:
        p.add_argument(f"--{name}")
    o = p.parse_args()
    exe = REPO / ".local/bin/nfsu_validate.exe"
    if not exe.is_file():
        sys.exit(f"{exe} is missing, build first: tools/build.py")
    out, jobs = o.out.resolve(), max(1, o.jobs)
    (out / "img").mkdir(parents=True, exist_ok=True)
    for pattern in OLD_RESULTS:  # --merge would mix them into the new report
        for old in out.glob(pattern):
            old.unlink()

    command = [str(exe), "-data", str(o.game.resolve() if o.game else machine.game_folder()), "--out", str(out)]
    for name in passed_on:
        if value := getattr(o, name):
            command += [f"--{name}", value]
    begin = time.monotonic()
    running = []
    for k in range(jobs):
        with (out / f"instanz-{k}.txt").open("wb") as text, (out / f"instanz-{k}-fehler.txt").open("wb") as errors:
            running.append(subprocess.Popen([*command, "--shard", f"{k}/{jobs}"], stdout=text, stderr=errors))
    print(f"{jobs} Instanzen gestartet, warte ...")
    for k, instance in enumerate(running):
        if code := instance.wait():
            # A crash becomes a finding in the result file of the instance, so it shows up in the report.
            errors = (out / f"instanz-{k}-fehler.txt").read_text(encoding="utf-8", errors="replace").splitlines()
            why = errors[0].replace("\t", " ") if errors else ""
            with (out / f"results-{k}.tsv").open("a", encoding="utf-8", newline="\n") as results:
                results.write(f"issue\tfehler\tinstanz {k}/{jobs}\tExitcode {code} (0x{code & 0xffffffff:08X}) {why}\n")
            print(f"Instanz {k}/{jobs} endete mit Exitcode {code} (0x{code & 0xffffffff:08X})", file=sys.stderr)
    run(exe, "--merge", "--out", out, failure="merging the results failed")
    print(f"Dauer: {time.monotonic() - begin:.1f} s mit {jobs} Instanzen")


if __name__ == "__main__":
    main()
