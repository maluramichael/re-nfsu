# Holt die Spieldaten von usagi (C:/Games/NFS Underground) nach .local/game, nur fehlende Dateien.
#   pwsh -File tools/fetch-game.ps1
# Exes, DLLs und Treiber der Installation bleiben drüben, die Engine braucht nur die Daten.
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$xpctl = "D:/development/projects/homelab/xpctl/client/xpctl.py"
$remote = "C:/Games/NFS Underground"
$local = Join-Path $repo ".local/game"
$env:PYTHONIOENCODING = "utf-8"

$listing = & uv run --no-project python $xpctl --host 192.168.2.20 ls -r --files $remote
$files = foreach ($line in $listing) {
	if ($line -match "^\s*[\d.]+\s+\S+\s+\S+\s+\S+\s+(C:/Games/NFS Underground\\.+)$") { $Matches[1] }
}
$skip = '\.(exe|dll|sys|ico|log)$'
$n = 0
foreach ($f in $files) {
	$rel = $f.Substring($remote.Length + 1) -replace '\\', '/'
	if ($rel -match $skip) { continue }
	$dst = Join-Path $local $rel
	if (Test-Path $dst) { continue }
	New-Item -ItemType Directory -Force (Split-Path -Parent $dst) | Out-Null
	& uv run --no-project python $xpctl --host 192.168.2.20 get "$remote/$rel" $dst | Out-Null
	if ($LASTEXITCODE -ne 0) { Write-Warning "nicht geholt: $rel" } else { $n++ }
}
Write-Host "$n Dateien geholt nach $local"
