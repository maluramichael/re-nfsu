# nfsu.exe auf dem XP-Testrechner starten, Bildschirmfoto und Log holen, alles wieder abräumen.
#   pwsh -File tools/run-xp.ps1 [-Seconds 15] ["-ExtraArgs:-car RX7"]
# (-ExtraArgs mit Doppelpunkt: ein Wert, der mit '-' beginnt, gilt bei pwsh -File sonst als neuer Parameter.)
# Steuert den Rechner über xpctl (eigenes Werkzeug), Angaben aus .local/machine.json (tools/machine.ps1).
# Holt das xpctl-Lock, bricht ab, wenn der Rechner belegt ist oder dort ein Spiel läuft.
# Die Exe liegt während des Laufs als nfsu.exe im Spielverzeichnis, Speed.exe bleibt unangetastet.
param([int]$Seconds = 15, [string]$ExtraArgs = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "machine.ps1")
$cfg = Get-MachineConfig $repo
$game = $cfg.xp_game_dir
$exe = Join-Path $repo ".local/bin/nfsu.exe"
$shots = $cfg.screenshots
$env:PYTHONIOENCODING = "utf-8"
function Invoke-Xpctl([string[]]$a) { & uv run --no-project python $cfg.xpctl --host $cfg.xp_host @a }

if (-not (Test-Path $exe)) { throw "erst bauen: pwsh -File tools/build.ps1" }
Invoke-Xpctl @("lock", $cfg.xp_lock, "--minutes", "10")
if ($LASTEXITCODE -ne 0) { throw "XP-Rechner belegt (Lock), später erneut" }
try {
	$ps = Invoke-Xpctl @("ps") | Out-String
	if ($ps -match "(?i)speed\.exe|nfsu\.exe") { throw "auf dem XP-Rechner läuft schon NFSU" }
	New-Item -ItemType Directory -Force $shots | Out-Null
	Invoke-Xpctl @("put", $exe, "$game/nfsu.exe") | Select-Object -Last 1
	try {
		Invoke-Xpctl @("run", "--detach", "--cwd", $game, "`"$game/nfsu.exe`" -quit $($Seconds + 10) $ExtraArgs") | Select-Object -Last 1
		Start-Sleep -Seconds $Seconds
		$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
		$shot = Join-Path $shots "nfsu-$stamp.png"
		Invoke-Xpctl @("shot", "--out", $shot) | Select-Object -Last 1
		$log = Join-Path $repo ".local/nfsu-xp.log"
		Invoke-Xpctl @("get", "$game/nfsu.log", $log) | Select-Object -Last 1
		Get-Content $log
		Write-Host "Bildschirmfoto: $shot"
	}
	finally {
		Invoke-Xpctl @("kill", "nfsu.exe") 2>$null | Out-Null
		Start-Sleep -Seconds 2
		Invoke-Xpctl @("rm", "$game/nfsu.exe") | Out-Null
		Invoke-Xpctl @("rm", "$game/nfsu.log") | Out-Null
	}
}
finally {
	Invoke-Xpctl @("unlock", $cfg.xp_lock) | Out-Null
}
