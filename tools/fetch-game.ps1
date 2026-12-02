# Holt die Spieldaten vom XP-Testrechner (Spielverzeichnis xp_game_dir) nach .local/game, nur fehlende Dateien.
#   pwsh -File tools/fetch-game.ps1
# Steuert den Rechner über xpctl, Angaben aus .local/machine.json (tools/machine.ps1). Ohne Testrechner den Inhalt
# der eigenen Installation (Ordner Cars, Tracks, FrontEnd, Global, Sound, fx usw.) von Hand nach .local/game kopieren.
# Exes, DLLs und Treiber der Installation bleiben drüben, die Engine braucht nur die Daten.
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "machine.ps1")
$cfg = Get-MachineConfig $repo
$remote = $cfg.xp_game_dir
$local = Join-Path $repo ".local/game"
$env:PYTHONIOENCODING = "utf-8"
function Invoke-Xpctl([string[]]$a) { & uv run --no-project python $cfg.xpctl --host $cfg.xp_host @a }

$listing = Invoke-Xpctl @("ls", "-r", "--files", $remote)
$prefix = [regex]::Escape($remote)
$files = foreach ($line in $listing) {
	if ($line -match "^\s*[\d.]+\s+\S+\s+\S+\s+\S+\s+($prefix\\.+)$") { $Matches[1] }
}
$skip = '\.(exe|dll|sys|ico|log)$'
$n = 0
foreach ($f in $files) {
	$rel = $f.Substring($remote.Length + 1) -replace '\\', '/'
	if ($rel -match $skip) { continue }
	$dst = Join-Path $local $rel
	if (Test-Path $dst) { continue }
	New-Item -ItemType Directory -Force (Split-Path -Parent $dst) | Out-Null
	Invoke-Xpctl @("get", "$remote/$rel", $dst) | Out-Null
	if ($LASTEXITCODE -ne 0) { Write-Warning "nicht geholt: $rel" } else { $n++ }
}
Write-Host "$n Dateien geholt nach $local"
