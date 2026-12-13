# Stellen mit Rollwinkel über 45 Grad aus dem Log eines Autopilot-Laufs (#3994), je Stelle Event und Videozeit.
#   pwsh -File tools/roll-spots.ps1              neuestes Log aus .local/video und .local/autopilot
#   pwsh -File tools/roll-spots.ps1 <log>
# Exit 1, wenn es Stellen gibt.
param([string]$Log = "")
$repo = Split-Path $PSScriptRoot -Parent
if (-not $Log) {
	$Log = Get-ChildItem (Join-Path $repo ".local/video/run-*.log"), (Join-Path $repo ".local/autopilot/run-*.log") -ErrorAction SilentlyContinue |
		Sort-Object LastWriteTime | Select-Object -Last 1 -ExpandProperty FullName
	if (-not $Log) { throw "kein Log gefunden" }
}
$spots = @(Select-String -LiteralPath $Log -Pattern "Rolle: (Event.*)$" -Encoding utf8 | ForEach-Object { $_.Matches[0].Groups[1].Value })
"$Log"
$spots
"$($spots.Count) Stellen über 45 Grad"
exit [int]($spots.Count -gt 0)
