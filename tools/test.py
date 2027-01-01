"""Runs the cases of nfsu_test in several processes, one case per process, and merges what they say.

    uv run --no-project python -I tools/test.py [part of a case name | =case name] [-j N] [--game <folder>] [--exe <file>]

Build first (tools/build.py, build-mac.sh or build-linux.sh). Every worker has its own copy of the test program in
.local/shard-<n>/, because it puts its temp folder beside itself. A run without a filter writes
.local/bin/test-results.json on every system, like nfsu_test.exe in one process does; tools/progress.py --record reads
it. Without a filter only failed cases show their output.
Model: tools/test.py of the Future Cop rebuild.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine
from machine import REPO, WINDOWS

EXE = REPO / {"win32": ".local/bin/nfsu_test.exe", "darwin": ".local/build-mac/tests/nfsu_test"}.get(
    sys.platform, ".local/build-linux/tests/nfsu_test")
RESULTS = REPO / ".local/bin/test-results.json"
TIMES = REPO / ".local/test-times.json"
# Longest first, as long as TIMES does not know them.
SLOWEST = ("online_play_lobby_race", "net_race_two_programs", "race_ai_finish_all_tracks",
           *(f"career_all_stages_drive_{part}" for part in range(1, 6)))
# A quarter of the workers takes the cases of less than QUICK_S first, shortest first, the others the longest first. A
# broken rule shows in a quick case after seconds instead of after the long races; the end of the run stays with the
# longest case (measured in one full run each, same test program: a broken quick case failed after 224.2 s before,
# after 10.8 s now).
QUICK_S = 2.0
TIMEOUT_S = 1800  # what the test program takes without NFSU_TEST_TIMEOUT_S
GRACE_S = 60  # the test program ends itself, this is for one that cannot even do that
VERDICT = re.compile(r"^(?:BESTANDEN|FEHLGESCHLAGEN) \((\d+) Fehler, (\d+) ", re.M)
PROGRESS = re.compile(r"^\s+Fortschritt (.+): (\d+) von (\d+)", re.M)


def longest_first(names: list[str], times: dict[str, float]) -> list[str]:
    return sorted(names, key=lambda n: -times.get(n, float("inf") if n in SLOWEST else 0))


def read_case(name: str, code: int, output: str) -> dict:
    """What the process of one case said. Without a verdict or with an unexplained exit code it crashed: one failure."""
    verdict = VERDICT.search(output)
    failures = int(verdict[1]) if verdict else 0
    if not failures and (code or not verdict):
        failures = 1
        output += f"\nFAIL {name}: exit code {code}\n"
    no_device = f"     {name} skipped, no graphics device" in output  # tests/no_device.cpp
    skipped = not failures and (no_device or int(verdict[2]) > 0)
    progress = {key: [int(done), int(total)] for key, done, total in PROGRESS.findall(output)}
    return {"failures": failures, "skipped": skipped, "progress": progress, "output": output}


def merge(names: list[str], done: dict[str, dict]) -> dict:
    """test-results.json as the test program writes it, the cases in its order."""
    progress = {key: value for name in names for key, value in done[name]["progress"].items()}
    return {"failures": sum(done[n]["failures"] for n in names),
            "cases": {n: not done[n]["failures"] for n in names if not done[n]["skipped"]},
            "skipped": [n for n in names if done[n]["skipped"]],
            "progress": dict(sorted(progress.items()))}


def copy_programs(source: Path, worker: Path) -> None:
    """The test program and the programs and libraries beside it."""
    shutil.rmtree(worker, ignore_errors=True)
    worker.mkdir(parents=True, exist_ok=True)
    for file in source.iterdir():
        if file.is_file() and (file.suffix.lower() in (".exe", ".dll") if WINDOWS else os.access(file, os.X_OK)):
            shutil.copy2(file, worker)


class Runner:
    def __init__(self, exe: Path, game: Path, names: list[str], times: dict[str, float], show_all: bool):
        self.exe, self.game, self.times, self.show_all = exe, game, times, show_all
        self.waiting = longest_first(names, times)
        self.total = len(names)
        self.done: dict[str, dict] = {}
        self.running: set[subprocess.Popen] = set()
        self.stopped = False
        self.lock = threading.Lock()
        self.env = dict(os.environ, NFSU_BACKGROUND="1", SDL_AUDIODRIVER="dummy")
        self.env.setdefault("NFSU_TEST_MEM_MB", "4096")
        seconds = int(self.env.get("NFSU_TEST_TIMEOUT_S") or TIMEOUT_S)
        self.timeout = seconds + GRACE_S if seconds else None

    def run(self, jobs: int) -> None:
        workers = [REPO / f".local/shard-{n}" for n in range(jobs)]
        for worker in workers:
            copy_programs(self.exe.parent, worker)
        quick = jobs // 4
        threads = [threading.Thread(target=self.work, args=(worker, n < quick), daemon=True)
                   for n, worker in enumerate(workers)]
        try:
            for thread in threads:
                thread.start()
            for thread in threads:
                thread.join()
        finally:
            self.stop()

    def stop(self) -> None:
        with self.lock:
            self.stopped = True
            for process in self.running:
                self.kill(process)

    @staticmethod
    def kill(process: subprocess.Popen) -> None:
        """Ends the test program and whatever it started."""
        if WINDOWS:
            subprocess.run(["taskkill", "/PID", str(process.pid), "/T", "/F"], capture_output=True)
            return
        try:
            os.killpg(process.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass

    def work(self, worker: Path, quick: bool) -> None:
        while name := self.take(quick):
            begin = time.monotonic()
            try:
                case = read_case(name, *self.run_case(name, worker))
            except Exception as error:  # a worker that dies must not lose its case
                case = read_case(name, 1, f"{type(error).__name__}: {error}")
            self.finish(name, case, time.monotonic() - begin)

    def take(self, quick: bool) -> str | None:
        """The next case: for a quick worker the shortest while it is quick, else the longest."""
        with self.lock:
            if not self.waiting or self.stopped:
                return None
            if quick and self.times.get(self.waiting[-1], 0) < QUICK_S:
                return self.waiting.pop()
            return self.waiting.pop(0)

    def run_case(self, name: str, worker: Path) -> tuple[int, str]:
        flags = {"creationflags": subprocess.BELOW_NORMAL_PRIORITY_CLASS} if WINDOWS else {"start_new_session": True}
        with self.lock:
            if self.stopped:
                return 1, "stopped"
            process = subprocess.Popen([worker / self.exe.name, self.game, "=" + name], cwd=REPO, env=self.env,
                                       stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **flags)
            self.running.add(process)
        try:
            output, _ = process.communicate(timeout=self.timeout)
            code = process.returncode
        except subprocess.TimeoutExpired:
            self.kill(process)
            output, _ = process.communicate()
            code = 124
        with self.lock:
            self.running.discard(process)
        return code, output.decode("utf-8", errors="replace")

    def finish(self, name: str, case: dict, seconds: float) -> None:
        with self.lock:
            if self.stopped:
                return
            self.done[name] = case
            if not case["skipped"]:
                self.times[name] = round(seconds, 1)
            if case["failures"] or self.show_all:
                print(case["output"].rstrip())
            if len(self.done) % 100 == 0:
                print(f"{len(self.done)} of {self.total} cases")


def list_cases(exe: Path, wanted: str) -> list[str]:
    listed = subprocess.run([exe, "--list"], capture_output=True, encoding="utf-8", timeout=60, check=True).stdout.split()
    if wanted.startswith("="):
        return [n for n in listed if n == wanted[1:]]
    return [n for n in listed if wanted in n]


def read_times() -> dict[str, float]:
    try:
        return json.loads(TIMES.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def report(merged: dict, times: dict[str, float], seconds: float, jobs: int) -> None:
    print("Slowest cases:")
    for name in sorted(merged["cases"], key=lambda n: -times[n])[:10]:
        print(f"{times[name]:9.1f} s  {name}")
    failed = [name for name, passed in merged["cases"].items() if not passed]
    for what, names in (("skipped", merged["skipped"]), ("failed", failed)):
        if names:
            print(f"{what}: {' '.join(names)}")
    print(f"{'FAILED' if failed else 'PASSED'}: {len(merged['cases'])} cases ran, {len(failed)} failed, "
          f"{len(merged['skipped'])} skipped, {seconds:.0f} s with {jobs} processes")


def parse(argv: list[str] | None) -> argparse.Namespace:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("filter", nargs="?", default="")
    half = max(1, (os.cpu_count() or 2) // 2)  # the machine is used on the side
    p.add_argument("-j", "--jobs", type=int, default=half, help=f"processes at once (default: half the cores, {half})")
    p.add_argument("--game", type=Path, metavar="FOLDER")
    p.add_argument("--exe", type=Path, default=EXE)
    o = p.parse_args(argv)
    if o.jobs < 1:
        p.error("-j needs at least 1")
    return o


def main(argv: list[str] | None = None) -> int:
    o = parse(argv)
    exe = o.exe.resolve()
    if not exe.is_file():
        sys.exit(f"{exe} is missing, build first: tools/build.py")
    names = list_cases(exe, o.filter)
    if not names:
        sys.exit(f"no test case matches '{o.filter}'")
    if not o.filter:
        RESULTS.unlink(missing_ok=True)  # after a crash no old result may be recorded
    if not WINDOWS:
        os.nice(10)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))  # through Runner.stop, which ends the test programs
    times = read_times()
    jobs = min(o.jobs, len(names))
    game = (o.game or machine.game_folder(required=False)).resolve()
    print(f"{len(names)} cases with {jobs} processes, game data: {game}")
    runner = Runner(exe, game, names, times, show_all=bool(o.filter))
    start = time.monotonic()
    runner.run(jobs)
    TIMES.write_text(json.dumps(times, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    merged = merge(names, runner.done)
    report(merged, times, time.monotonic() - start, jobs)
    if not o.filter:
        RESULTS.parent.mkdir(parents=True, exist_ok=True)
        RESULTS.write_text(json.dumps(merged, indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
        print(f"results: {RESULTS}")
    return 1 if merged["failures"] else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(errors="replace")  # a Windows console or file is cp1252, a test may print anything
    sys.exit(main())
