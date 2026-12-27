"""Shared by the tools. "python -I" leaves the folder of the script out of the search path, so every user needs:

    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import machine
"""
from __future__ import annotations

import contextlib
import os
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
WINDOWS = sys.platform == "win32"
PROGRAM = REPO / {"win32": ".local/bin/nfsu.exe", "darwin": ".local/build-mac/app/nfsu"}.get(
    sys.platform, ".local/build-linux/app/nfsu")
BUILD_WAIT_S = 1800
SLOTS = "re-build-slot-"  # the other projects use the same names

for stream in (sys.stdout, sys.stderr):
    if hasattr(stream, "reconfigure"):
        stream.reconfigure(encoding="utf-8", errors="replace", line_buffering=True)


def git(*args: str) -> str:
    """Output of git in this repo, empty when it fails."""
    done = subprocess.run(["git", "-c", "core.quotepath=off", *args], cwd=REPO, capture_output=True, encoding="utf-8")
    return done.stdout.strip() if done.returncode == 0 else ""


def main_worktree() -> Path:
    """The folder with the common .git: a linked work tree has no game data of its own."""
    common = git("rev-parse", "--path-format=absolute", "--git-common-dir")
    return Path(common).parent if common else REPO


def game_folder(required: bool = True) -> Path:
    """.local/game here or in the main work tree, else NFSU_GAME_DIR, else ~/Games/nfsu like the build scripts."""
    places = [REPO / ".local/game", main_worktree() / ".local/game",
              Path(os.environ.get("NFSU_GAME_DIR") or Path.home() / "Games/nfsu")]
    for place in places:
        if place.is_dir():
            return place
    if required:
        sys.exit("no game data, looked in: " + ", ".join(map(str, places)))
    return places[0]


def run(*command: str | Path, failure: str = "") -> None:
    """Runs a command in the repo and ends the tool when it fails."""
    code = subprocess.run([str(part) for part in command], cwd=REPO).returncode
    if code:
        sys.exit(f"{failure or Path(command[0]).name + ' failed'} (exit {code})")


def minimised(show: int = 7) -> dict:
    """Arguments of Popen for a game window that starts minimised, 7: without taking the focus."""
    if not WINDOWS:
        return {}
    return {"startupinfo": subprocess.STARTUPINFO(dwFlags=subprocess.STARTF_USESHOWWINDOW, wShowWindow=show)}


@contextlib.contextmanager
def build_slot():
    """At most two heavy builds on a Windows machine, over all work trees and projects.

    Two mutexes, not a semaphore: a killed process gives its slot back, Windows calls it abandoned (NFS-6203).
    """
    if not WINDOWS:
        yield
        return
    import ctypes
    from ctypes import wintypes
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateMutexW.restype = wintypes.HANDLE
    kernel.CreateMutexW.argtypes = [wintypes.LPVOID, wintypes.BOOL, wintypes.LPCWSTR]
    kernel.WaitForMultipleObjects.restype = wintypes.DWORD
    kernel.WaitForMultipleObjects.argtypes = [wintypes.DWORD, ctypes.POINTER(wintypes.HANDLE), wintypes.BOOL, wintypes.DWORD]
    kernel.ReleaseMutex.argtypes = kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    slots = (wintypes.HANDLE * 2)()
    for n in range(2):
        slots[n] = kernel.CreateMutexW(None, False, f"{SLOTS}{n + 1}")
        if not slots[n]:
            raise ctypes.WinError(ctypes.get_last_error())
    try:
        for _ in range(BUILD_WAIT_S):  # one second each, so that Ctrl+C works
            got = kernel.WaitForMultipleObjects(2, slots, False, 1000)
            if got != 0x102:  # WAIT_TIMEOUT
                break
        else:
            sys.exit("two other builds are still running after 30 minutes, try again later")
        if got & ~0x80 not in (0, 1):  # 0x80: abandoned, still ours
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            yield
        finally:
            kernel.ReleaseMutex(slots[got & ~0x80])
    finally:
        for slot in slots:
            kernel.CloseHandle(slot)
