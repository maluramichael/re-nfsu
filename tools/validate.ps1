# Startet nfsu_validate.exe in n parallelen Instanzen (--shard k/n), wartet auf alle und führt die Ergebnisse
# zu einem Bericht zusammen (.local/validate/report.html und report.json).
#   pwsh -File tools/validate.ps1 [-Jobs 8] [-Game <spielverzeichnis>] [-Out <ordner>] [-Only files,cars,tracks,scenarios]
#                                 [-Filter <text>] [-Size 640x480] [-Views 4] [-Points 4]
# Vorher bauen: pwsh -File tools/build.ps1 (legt nfsu_validate.exe nach .local/bin).
param(
	[int]$Jobs = [Math]::Min(8, [Environment]::ProcessorCount),
	[string]$Game = "",
	[string]$Out = "",
	[string]$Only = "",
	[string]$Filter = "",
	[string]$Size = "",
	[int]$Views = 0,
	[int]$Points = 0
)
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $repo ".local/bin/nfsu_validate.exe"
if (-not (Test-Path $exe)) { throw "nfsu_validate.exe fehlt, erst bauen: pwsh -File tools/build.ps1" }
if (-not $Game) {
	$Game = Join-Path $repo ".local/game"
	if (-not (Test-Path $Game)) {
		. (Join-Path $PSScriptRoot "machine.ps1")
		$Game = Join-Path (Get-MainWorktree $repo) ".local/game"
	}
}
if (-not $Out) { $Out = Join-Path $repo ".local/validate" }
if ($Jobs -lt 1) { $Jobs = 1 }

# Alte Ergebnisse weg, sonst mischt --merge sie in den neuen Bericht.
New-Item -ItemType Directory -Force (Join-Path $Out "img") | Out-Null
Get-ChildItem -Path $Out -File |
	Where-Object { $_.Name -like "results-*.tsv" -or $_.Name -like "report.*" -or $_.Name -like "nfsu_validate-*.log" -or $_.Name -like "instanz-*.txt" } |
	Remove-Item -Force
Get-ChildItem (Join-Path $Out "img") -File -Filter "*.png" | Remove-Item -Force

$common = @("-data", $Game, "--out", $Out)
if ($Only) { $common += @("--only", $Only) }
if ($Filter) { $common += @("--filter", $Filter) }
if ($Size) { $common += @("--size", $Size) }
if ($Views -gt 0) { $common += @("--views", "$Views") }
if ($Points -gt 0) { $common += @("--points", "$Points") }

$watch = [Diagnostics.Stopwatch]::StartNew()
$procs = @()
for ($k = 0; $k -lt $Jobs; $k++) {
	# Start-Process fügt die Argumente mit Leerzeichen zusammen: Werte mit Leerzeichen selbst in Anführungszeichen.
	$argList = ($common + @("--shard", "$k/$Jobs")) | ForEach-Object { if ($_ -match "\s") { "`"$_`"" } else { $_ } }
	$p = Start-Process -FilePath $exe -ArgumentList $argList -NoNewWindow -PassThru `
		-RedirectStandardOutput (Join-Path $Out "instanz-$k.txt") -RedirectStandardError (Join-Path $Out "instanz-$k-fehler.txt")
	$null = $p.Handle  # ohne gemerktes Handle liefert ExitCode nach dem Ende $null
	$procs += $p
}
Write-Host "$Jobs Instanzen gestartet, warte ..."
$procs | Wait-Process

for ($k = 0; $k -lt $Jobs; $k++) {
	$code = $procs[$k].ExitCode
	if ($code -ne 0) {
		# Absturz oder Abbruch: als Befund in die Ergebnisdatei der Instanz, damit er im Bericht steht.
		$hex = "0x{0:X8}" -f ([uint32]([int64]$code -band 0xffffffff))
		$why = (Get-Content (Join-Path $Out "instanz-$k-fehler.txt") -ErrorAction SilentlyContinue | Select-Object -First 1) -replace "`t", " "
		Add-Content -Path (Join-Path $Out "results-$k.tsv") -Value "issue`tfehler`tinstanz $k/$Jobs`tExitcode $code ($hex) $why" -Encoding utf8NoBOM
		Write-Warning "Instanz $k/$Jobs endete mit Exitcode $code ($hex)"
	}
}

& $exe --merge --out $Out
if ($LASTEXITCODE -ne 0) { throw "Zusammenführen fehlgeschlagen" }
Write-Host ("Dauer: {0:N1} s mit {1} Instanzen" -f $watch.Elapsed.TotalSeconds, $Jobs)
