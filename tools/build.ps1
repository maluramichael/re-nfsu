# Baut nfsu.exe, Launcher, Setup und nfsu_test.exe (Release, Win32, v141_xp) nach .local/bin und lässt den Test laufen.
#   pwsh -File tools/build.ps1 [-NoTest] [-Version x.y.z] [-Game <spielverzeichnis>]
# Braucht Visual Studio 2022 mit "MSVC v141 x86/x64 (14.16)" und "C++ Windows XP Support for VS 2017 (v141)".
param([switch]$NoTest, [string]$Version = "", [string]$Game = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
# Erst die Namensprüfung: gleiche Typnamen in zwei Headern sind eine ODR-Verletzung, die der Linker nicht meldet (Handbuch 17).
& (Join-Path $PSScriptRoot "check-names.ps1")
# Spieldaten: eigene .local/game, sonst die des Hauptarbeitsbaums (Worktrees haben keine Kopie).
if (-not $Game) {
	$Game = Join-Path $repo ".local/game"
	if (-not (Test-Path $Game)) {
		. (Join-Path $PSScriptRoot "machine.ps1")
		$Game = Join-Path (Get-MainWorktree $repo) ".local/game"
	}
}
$build = Join-Path $repo ".local/build"
$bin = Join-Path $repo ".local/bin"

$configure = @()
if (-not (Test-Path (Join-Path $build "CMakeCache.txt"))) { $configure = @("-G", "Visual Studio 17 2022", "-A", "Win32", "-T", "v141_xp") }
if ($Version) { $configure += "-DNFSU_VERSION=$Version" }
if ($configure.Count) {
	cmake -S $repo -B $build @configure
	if ($LASTEXITCODE -ne 0) { throw "CMake-Konfiguration fehlgeschlagen" }
}
# Höchstens zwei Builds gleichzeitig auf dem Rechner (parallele Worktrees, der Rechner wird nebenher benutzt).
# Zwei Mutexe statt einer Semaphore: die Sperre eines abgeschossenen Prozesses gibt Windows als "abandoned" weiter.
$slots = [System.Threading.WaitHandle[]]@([System.Threading.Mutex]::new($false, "re-build-slot-1"), [System.Threading.Mutex]::new($false, "re-build-slot-2"))
try { $slot = [System.Threading.WaitHandle]::WaitAny($slots, 1800000) }
catch [System.Threading.AbandonedMutexException] { $slot = $_.Exception.MutexIndex }
if ($slot -eq [System.Threading.WaitHandle]::WaitTimeout) { throw "nach 30 min noch zwei andere Builds: später erneut" }
try {
	cmake --build $build --config Release -- /nologo /v:minimal /p:XPDeprecationWarning=false
	if ($LASTEXITCODE -ne 0) { throw "Build fehlgeschlagen" }
}
finally { $slots[$slot].ReleaseMutex(); $slots | ForEach-Object Dispose }

New-Item -ItemType Directory -Force $bin | Out-Null
$built = "app/Release/nfsu.exe", "launcher/Release/re-nfsu-launcher.exe", "setup/Release/re-nfsu-setup.exe", "tests/Release/nfsu_test.exe"
foreach ($exe in $built) {
	Copy-Item (Join-Path $build $exe) $bin -Force
}
Write-Host "gebaut in ${bin}: $(($built | Split-Path -Leaf) -join ', ')"

if (-not $NoTest) {
	$env:NFSU_BACKGROUND = "1"  # Testfenster ohne Fokus ganz hinten (engine/core/background.h)
	& (Join-Path $bin "nfsu_test.exe") $Game
	if ($LASTEXITCODE -ne 0) { throw "nfsu_test fehlgeschlagen" }
}
