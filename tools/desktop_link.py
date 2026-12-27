"""Puts a link "re-nfsu (dev)" on the Windows desktop that starts the newest local build from .local/bin.

    uv run --no-project python -I tools/desktop_link.py [<name>]

tools/build.py overwrites .local/bin with every build. The link starts the launcher if there is one, else the engine,
both with -data .local/game. Close them before a build, a running program cannot be replaced.
"""
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine

# Only the shell of Windows writes .lnk files; its COM object is one call away in the PowerShell that Windows brings.
# The values come as environment variables, so nothing needs quoting.
SCRIPT = """$ErrorActionPreference = 'Stop'
$file = Join-Path ([Environment]::GetFolderPath('Desktop')) "$env:LINK_NAME.lnk"
$link = (New-Object -ComObject WScript.Shell).CreateShortcut($file)
$link.TargetPath = $env:LINK_TARGET; $link.Arguments = $env:LINK_ARGS; $link.WorkingDirectory = $env:LINK_FOLDER
$link.IconLocation = "$env:LINK_TARGET,0"; $link.Description = 're-nfsu: newest local build'; $link.Save()"""


def main() -> None:
    if not machine.WINDOWS:
        sys.exit("only for Windows; on a Mac tools/build-mac.sh -a installs NFSU.app")
    name = sys.argv[1] if len(sys.argv) > 1 else "re-nfsu (dev)"
    folder = machine.REPO / ".local/bin"
    target = next((folder / exe for exe in ("re-nfsu-launcher.exe", "nfsu.exe") if (folder / exe).is_file()), None)
    if not target:
        sys.exit(f"no program in {folder}, first tools/build.py")
    env = {**os.environ, "LINK_NAME": name, "LINK_TARGET": str(target), "LINK_FOLDER": str(folder),
           "LINK_ARGS": f'-data "{machine.game_folder()}"'}
    if subprocess.run(["powershell", "-NoProfile", "-Command", SCRIPT], env=env).returncode:
        sys.exit("link not written")
    print(f"link on the desktop: {name} -> {target}")


if __name__ == "__main__":
    main()
