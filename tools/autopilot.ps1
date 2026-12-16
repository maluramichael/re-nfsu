# Der Autopilot spielt die Karriere in einem Lauf vom Programmstart bis zum Abspann (docs/durchspielen.md).
# Lokal vor dem Push; braucht die Spieldaten, auf GitHub läuft er nicht. Unsichtbar, ohne Fokus und Ton.
#   pwsh -File tools/autopilot.ps1                         voller Lauf mit frischem Profil
#   pwsh -File tools/autopilot.ps1 -To 8                   nur bis Event 8 gewonnen ist (nfsu.exe -autopilot-to 8)
#   pwsh -File tools/autopilot.ps1 -From 23 [-To 30]       ab Event 23 mit dem Schnappschuss des letzten Laufs
#                                                          (nfsu.exe -autopilot-from 23; oder NFSU_PLAY_FROM/_TO)
#   [-TimeoutMinutes 240] [-Difficulty 0..2] [-Overcar "3,2.2"] [-Game <spielverzeichnis>]
#   [-Bin <ordner mit nfsu.exe>]  zum Beispiel eine Kopie, damit währenddessen gebaut werden kann
#   pwsh -File tools/autopilot.ps1 -Record <ordner> -To 7  als Video 1920x1080 mit Ton (ohne EA Trax) in 1x (braucht ffmpeg im
#                                                          PATH), dazu eine .txt mit Commit, Dauer und Hilfen
# Bei -Record gilt für nfsu.exe und ffmpeg je 4096 MB Speicher (NFSU_TEST_MEM_MB ändert es; mit 1536 MB scheitert x264).
# Vorher bauen: pwsh -File tools/build.ps1. Log und Profil liegen in .local/autopilot/, bei -Record in .local/video/.
# Exit 0: Ziel erreicht und außer dem Über-Auto keine Hilfe. Sonst 1 (Prüfung), 2 (Hänger), 124 (Zeitlimit).
param(
	[int]$From = $(if ($env:NFSU_PLAY_FROM) { [int]$env:NFSU_PLAY_FROM } else { 0 }),
	[int]$To = $(if ($env:NFSU_PLAY_TO) { [int]$env:NFSU_PLAY_TO } else { 0 }),
	[int]$TimeoutMinutes = 240,
	[ValidateRange(0, 2)][int]$Difficulty = 1,
	[string]$Overcar = "",
	[string]$Game = "",
	[string]$Bin = "",
	[string]$Record = ""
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
$work = Join-Path $repo $(if ($Record) { ".local/video" } else { ".local/autopilot" })
$profiles = Join-Path $work "profiles"
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
New-Item -ItemType Directory -Force $work | Out-Null
if ($From) {
	$snapshot = Join-Path $profiles "snapshots/before-$From.txt"
	if (-not (Test-Path $snapshot)) { throw "kein Schnappschuss vor Event $From ($snapshot): erst einen Lauf bis dorthin fahren" }
}
elseif (Test-Path $profiles) {
	# Frischer Lauf: der alte Stand samt Schnappschüssen bleibt unter anderem Namen liegen.
	Move-Item $profiles (Join-Path $work "profiles-vor-$stamp")
}

$argv = "-data `"$Game`" -autopilot -difficulty $Difficulty -profiles `"$profiles`""
# Teilstrecke: die Engine legt den Schnappschuss selbst als Profil an (-autopilot-from) und hört selbst auf (-autopilot-to).
if ($From) { $argv += " -autopilot-from $From" }
if ($To) { $argv += " -autopilot-to $To" }
if ($Record) {
	$commit = git -C $repo rev-parse --short HEAD
	New-Item -ItemType Directory -Force $Record | Out-Null
	$video = Join-Path (Resolve-Path $Record).Path "$(Get-Date -Format yyyyMMdd)-re-nfsu-$commit.mp4"
	$argv += " -showcase-record `"$video`" -showcase-nomusic"
}
else { $argv += " -turbo -mute" }

# Läuft der Bildschirmschoner, gibt Windows kein Direct3D9-Gerät her, auch nicht für den Lauf ohne Bild. Wirksam ist
# das Beenden von *.scr, während des ganzen Laufs immer wieder. Das Abschalten per SystemParametersInfo (nicht
# gespeichert, flags 0) schlägt in manchen Umgebungen fehl (Fehler 329, Ursache offen), darauf ist kein Verlass.
$saver = Add-Type -PassThru -Namespace Nfsu -Name Saver -MemberDefinition '[DllImport("user32.dll")] public static extern bool SystemParametersInfo(uint action, uint param, System.IntPtr value, uint flags);'
$saverWasOn = (Get-ItemProperty "HKCU:\Control Panel\Desktop").ScreenSaveActive -eq "1"
function Disable-Saver {
	[void]$saver::SystemParametersInfo(0x11, 0, [IntPtr]::Zero, 0)
	Get-Process | Where-Object { $_.Path -like "*.scr" } | Stop-Process -Force -ErrorAction SilentlyContinue
}
Disable-Saver
if ($Overcar) { $argv += " -overcar $Overcar" }
$env:NFSU_BACKGROUND = "1"
$log = Join-Path $bin "nfsu.log"
Write-Host "Autopilot: $exe $argv (Zeitlimit $TimeoutMinutes min)"
$clock = [System.Diagnostics.Stopwatch]::StartNew()
try {
	$p = Start-Process $exe -ArgumentList $argv -WorkingDirectory $bin -WindowStyle Minimized -PassThru
	$null = $p.Handle  # sonst bleibt ExitCode leer
	$timedOut = $false
	while (-not $p.WaitForExit(30000)) {
		Disable-Saver
		if ($clock.Elapsed.TotalMinutes -ge $TimeoutMinutes) { $timedOut = $true; $p.Kill(); $p.WaitForExit(); break }
	}
}
finally {
	# Läuft noch ffmpeg, nimmt ein anderer Lauf auf: der schaltet ihn selbst wieder ein.
	if ($saverWasOn -and -not (Get-Process ffmpeg -ErrorAction SilentlyContinue)) {
		[void]$saver::SystemParametersInfo(0x11, 1, [IntPtr]::Zero, 0)
	}
}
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
if ($Record) {
	$seconds = [double](ffprobe -v error -show_entries format=duration -of csv=p=0 $video)
	$end = if ($To) { "bis Event $To gewonnen" } else { "bis zum Abspann" }
	@(
		"Commit: $commit"
		"Dauer: $([TimeSpan]::FromSeconds([int]$seconds).ToString('hh\:mm\:ss'))"
		"Endpunkt: $end"
		($result -replace "^Autopilot: ", "")
	) | Set-Content ([IO.Path]::ChangeExtension($video, "txt")) -Encoding utf8
	Write-Host "Video: $video"
}
# Eine Teilstrecke belegt nichts über den ganzen Weg: -From übernimmt den Spielstand eines früheren Laufs, dessen
# Hilfen (Über-Auto) in der Ergebniszeile dieses Laufs nicht stehen.
if ($From) { Write-Host "BESTANDEN (Teilstrecke ab Event $From, Spielstand aus früherem Lauf: kein Nachweis für Weg und Hilfen davor)" }
elseif ($To) { Write-Host "BESTANDEN (Teilstrecke bis Event $To)" }
else { Write-Host "BESTANDEN" }
exit 0
