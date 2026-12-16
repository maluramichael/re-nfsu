# Frisch Gebautes direkt anspielen: startet nfsu.exe an der Stelle, um die es geht, ohne Menü und Intro. Ohne Namen
# kommt die Auswahl. Die Stellen stehen in tools/try.txt, je neuem Merkmal eine Zeile.
#   pwsh -File tools/try.ps1                  Liste, Nummer oder Name eingeben
#   pwsh -File tools/try.ps1 sprung           direkt starten, mit echter Maus und Tastatur
#   pwsh -File tools/try.ps1 sprung -Shot     unsichtbar: nach ein paar Sekunden ein Bild unter .local/shots, dann Ende
#   pwsh -File tools/try.ps1 alle -Shot       jede Stelle der Reihe nach unsichtbar, je ein Bild
#   pwsh -File tools/try.ps1 zuschauen [-From 3 -To 6] [-Speed 4]
#                                             der Autopilot fährt die Events als Kachel, ohne Fokus und Ton (braucht
#                                             Schnappschüsse aus tools/autopilot.ps1, Esc oder X beendet ihn)
# [-Card 3751] legt die Bilder zusätzlich nach ~/.claude/screenshots/re-nfsu/<Karte>/. [-Bin <ordner mit nfsu.exe>].
param(
	[string]$Name = "",
	[switch]$Shot,
	[int]$From = 1,
	[int]$To = 0,
	[string]$Speed = "4",
	[string]$Card = "",
	[string]$Bin = ""
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$presets = [ordered]@{}
foreach ($line in Get-Content -Encoding utf8 (Join-Path $PSScriptRoot "try.txt")) {
	if (-not $line.Trim() -or $line.StartsWith("#")) { continue }
	$n, $text, $switches = $line.Split("|")
	$presets[$n] = @{ name = $n; text = $text; args = $switches.Trim() }
}
if (-not $Name) {
	$i = 0
	foreach ($k in $presets.Keys) { $i++; Write-Host ("{0}  {1,-8} {2}" -f $i, $k, $presets[$k].text) }
	Write-Host "   alle      jede Stelle der Reihe nach (mit -Shot unsichtbar)"
	Write-Host "   zuschauen der Autopilot als Kachel"
	$pick = Read-Host "Nummer oder Name"
	$Name = if ($pick -match "^\d+$") { @($presets.Keys)[[int]$pick - 1] } else { $pick }
}
$bin = if ($Bin) { (Resolve-Path $Bin).Path } else { Join-Path $repo ".local/bin" }
$exe = Join-Path $bin "nfsu.exe"
if (-not (Test-Path $exe)) { throw "nfsu.exe fehlt, erst bauen: pwsh -File tools/build.ps1" }
$game = Join-Path $repo ".local/game"
if (-not (Test-Path $game)) {
	. (Join-Path $PSScriptRoot "machine.ps1")
	$game = Join-Path (Get-MainWorktree $repo) ".local/game"
}

function Start-Spot($spot) {
	$argv = "-data `"$game`" -skipintro " + $spot.args
	if ($Shot) {
		$shots = Join-Path $repo ".local/shots"
		New-Item -ItemType Directory -Force $shots | Out-Null
		$file = Join-Path $shots "try-$($spot.name).bmp"
		Remove-Item $file -ErrorAction SilentlyContinue
		$argv += " -mute -shot `"$file`" -shot-at 8"
		$p = Start-Process $exe -ArgumentList $argv -WorkingDirectory $bin -WindowStyle Minimized -PassThru
		$null = $p.Handle
		if (-not $p.WaitForExit(120000)) { $p.Kill(); throw "try: $($spot.name) nach 120 s abgebrochen" }
		if (-not (Test-Path $file)) { throw "try: $($spot.name) ohne Bild (Exit $($p.ExitCode)), Log $bin/nfsu.log" }
		Write-Host "Bild: $file (Exit $($p.ExitCode))"
		if ($Card) {  # Belege je Karte aufheben
			$keep = Join-Path $HOME ".claude/screenshots/re-nfsu/$Card"
			New-Item -ItemType Directory -Force $keep | Out-Null
			Copy-Item $file $keep -Force
		}
	}
	else { Start-Process $exe -ArgumentList $argv -WorkingDirectory $bin }
}

if ($Name -eq "zuschauen") {
	# Eigene Kopie der Schnappschüsse, damit der Lauf die Profile von tools/autopilot.ps1 nicht verändert.
	$source = Join-Path $repo ".local/autopilot/profiles/snapshots"
	if (-not (Test-Path (Join-Path $source "before-$From.txt"))) { throw "kein Schnappschuss vor Event $From, erst tools/autopilot.ps1 bis dorthin fahren" }
	$profiles = Join-Path $repo ".local/try/profiles"
	Remove-Item $profiles -Recurse -ErrorAction SilentlyContinue
	New-Item -ItemType Directory -Force (Join-Path $profiles "snapshots") | Out-Null
	Copy-Item "$source/*" (Join-Path $profiles "snapshots")
	$argv = "-data `"$game`" -showcase -showcase-speed $Speed -profiles `"$profiles`" -autopilot-from $From"
	if ($To) { $argv += " -autopilot-to $To" }
	Start-Process $exe -ArgumentList $argv -WorkingDirectory $bin
}
elseif ($Name -eq "alle") { foreach ($k in $presets.Keys) { Start-Spot $presets[$k] } }
elseif ($presets.Contains($Name)) { Start-Spot $presets[$Name] }
else { throw "try: '$Name' ist keine Stelle in tools/try.txt" }
