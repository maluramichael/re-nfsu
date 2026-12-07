# Der Autopilot spielt die Karriere in einem Lauf vom Programmstart bis zum Abspann (docs/durchspielen.md).
# Lokal vor dem Push; braucht die Spieldaten, auf GitHub läuft er nicht. Unsichtbar, ohne Fokus und Ton.
#   pwsh -File tools/autopilot.ps1                         voller Lauf mit frischem Profil
#   pwsh -File tools/autopilot.ps1 -To 8                   nur bis Event 8 gewonnen ist (oder NFSU_PLAY_TO)
#   pwsh -File tools/autopilot.ps1 -From 23 [-To 30]       ab Event 23 mit dem Schnappschuss des letzten Laufs
#                                                          (oder NFSU_PLAY_FROM)
#   [-TimeoutMinutes 240] [-Difficulty 0..2] [-Overcar "1.8,2.2"] [-Game <spielverzeichnis>]
#   [-Bin <ordner mit nfsu.exe>]  zum Beispiel eine Kopie, damit währenddessen gebaut werden kann
# Vorher bauen: pwsh -File tools/build.ps1. Log und Profil liegen in .local/autopilot/.
# Exit 0: Ziel erreicht und außer dem Über-Auto keine Hilfe. Sonst 1 (Prüfung), 2 (Hänger), 124 (Zeitlimit).
param(
	[int]$From = $(if ($env:NFSU_PLAY_FROM) { [int]$env:NFSU_PLAY_FROM } else { 0 }),
	[int]$To = $(if ($env:NFSU_PLAY_TO) { [int]$env:NFSU_PLAY_TO } else { 0 }),
	[int]$TimeoutMinutes = 240,
	[ValidateRange(0, 2)][int]$Difficulty = 1,
	[string]$Overcar = "",
	[string]$Game = "",
	[string]$Bin = ""
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$bin = if ($Bin) { (Resolve-Path $Bin).Path } else { Join-Path $repo ".local/bin" }
$exe = Join-Path $bin "nfsu.exe"
if (-not (Test-Path $exe)) { throw "nfsu.exe fehlt, erst bauen: pwsh -File tools/build.ps1" }
if (-not $Game) {
	$Game = Join-Path $repo ".local/game"
	if (-not (Test-Path $Game)) {
		. (Join-Path $PSScriptRoot "machine.ps1")
		$Game = Join-Path (Get-MainWorktree $repo) ".local/game"
	}
}
$work = Join-Path $repo ".local/autopilot"
$profiles = Join-Path $work "profiles"
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
New-Item -ItemType Directory -Force $work | Out-Null
if ($From) {
	$snapshot = Join-Path $profiles "snapshots/before-$From.txt"
	if (-not (Test-Path $snapshot)) { throw "kein Schnappschuss vor Event $From ($snapshot): erst einen Lauf bis dorthin fahren" }
	Copy-Item $snapshot (Join-Path $profiles "profile-Autopilot.txt") -Force
	Set-Content (Join-Path $profiles "profiles.txt") "Autopilot" -Encoding ascii
}
elseif (Test-Path $profiles) {
	# Frischer Lauf: der alte Stand samt Schnappschüssen bleibt unter anderem Namen liegen.
	Move-Item $profiles (Join-Path $work "profiles-vor-$stamp")
}

$argv = "-data `"$Game`" -autopilot -turbo -mute -difficulty $Difficulty -profiles `"$profiles`""
if ($Overcar) { $argv += " -overcar $Overcar" }
$env:NFSU_BACKGROUND = "1"
$env:NFSU_PLAY_TO = if ($To) { "$To" } else { "" }
$log = Join-Path $bin "nfsu.log"
Write-Host "Autopilot: $exe $argv (Zeitlimit $TimeoutMinutes min)"
$clock = [System.Diagnostics.Stopwatch]::StartNew()
$p = Start-Process $exe -ArgumentList $argv -WorkingDirectory $bin -WindowStyle Minimized -PassThru
$null = $p.Handle  # sonst bleibt ExitCode leer
$timedOut = -not $p.WaitForExit($TimeoutMinutes * 60 * 1000)
if ($timedOut) { $p.Kill(); $p.WaitForExit() }
$kept = Join-Path $work "run-$stamp.log"
Copy-Item $log $kept -Force
$lines = Get-Content $kept -Encoding utf8
$lines | Where-Object { $_ -match "^Autopilot: " } | ForEach-Object { Write-Host $_ }
Write-Host ("Dauer {0:hh\:mm\:ss}, Log {1}" -f $clock.Elapsed, $kept)

if ($timedOut) {
	Write-Host "ABBRUCH: Zeitlimit von $TimeoutMinutes Minuten"
	$lines | Select-Object -Last 15 | ForEach-Object { Write-Host "  $_" }
	exit 124
}
$result = $lines | Where-Object { $_ -match "^Autopilot: Ergebnis:" } | Select-Object -Last 1
if ($p.ExitCode -ne 0 -or -not $result) {
	Write-Host "ABBRUCH: Exit $($p.ExitCode)"
	exit $(if ($p.ExitCode) { $p.ExitCode } else { 1 })
}
$problems = @()
# Außer dem Über-Auto ist keine Hilfe erlaubt.
if ($result -notmatch "Hilfen: 0 \(keine\)" -and $result -notmatch "Hilfen: 1 \(Über-Auto [^)]*\)") { $problems += "andere Hilfen als das Über-Auto" }
if (-not $From -and -not $To) {
	if ($result -notmatch "Finale ja") { $problems += "Finale nicht erreicht" }
	if ($result -notmatch "Abspann ja") { $problems += "Abspann nicht erreicht" }
}
if ($problems.Count) {
	Write-Host "NICHT BESTANDEN: $($problems -join ', ')"
	exit 1
}
# Eine Teilstrecke belegt nichts über den ganzen Weg: -From übernimmt den Spielstand eines früheren Laufs, dessen
# Hilfen (Über-Auto) in der Ergebniszeile dieses Laufs nicht stehen.
if ($From) { Write-Host "BESTANDEN (Teilstrecke ab Event $From, Spielstand aus früherem Lauf: kein Nachweis für Weg und Hilfen davor)" }
elseif ($To) { Write-Host "BESTANDEN (Teilstrecke bis Event $To)" }
else { Write-Host "BESTANDEN" }
exit 0
