# Startet nfsu.exe in jedem Modus mit -shot und legt PNG-Bilder und Logs nach .local/shots.
#   pwsh -File tools/shots.ps1 [-Only race,menu] [-Copy <ordner>]
# Läuft auf dem Entwicklungsrechner ohne Bildschirmfoto: -shot speichert den D3D9-Bildpuffer.
param([string[]]$Only = @(), [string]$Copy = "", [string]$Game = "")
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing
$repo = Split-Path -Parent $PSScriptRoot
if (-not $Game) { $Game = Join-Path $repo ".local/game" }
$exe = Join-Path $repo ".local/bin/nfsu.exe"
$out = Join-Path $repo ".local/shots"
New-Item -ItemType Directory -Force $out | Out-Null
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
# pwsh -File übergibt "-Only menu,race" als einen Text: aufteilen. Unbekannte Namen brechen ab, sonst lief das Skript
# stumm ohne Aufnahme durch und alte Bilder blieben liegen (05.12.2026, Vergleiche gegen veraltete Dateien).
$Only = @($Only | ForEach-Object { $_ -split "," } | ForEach-Object { $_.Trim() } | Where-Object { $_ })

# Name, Argumente, Zeitgrenze in Sekunden
$runs = @(
	@{ Name = "car"; Args = @("-mode", "car", "-shot-at", "3"); Limit = 60 },
	@{ Name = "car-skyline"; Args = @("-mode", "car", "-car", "SKYLINE", "-paint", "GLOSS_L1_COLOR03", "-shot-at", "3"); Limit = 60 },
	@{ Name = "track"; Args = @("-mode", "track", "-shot-at", "4"); Limit = 120 },
	@{ Name = "menu"; Args = @("-mode", "menu", "-shot-at", "4"); Limit = 60 },
	@{ Name = "menu-track"; Args = @("-mode", "menu", "-keys", "accept,accept", "-shot-at", "5"); Limit = 60 },
	@{ Name = "default"; Args = @("-shot-at", "4"); Limit = 60 },
	@{ Name = "race-countdown"; Args = @("-mode", "race", "-shot-at", "1.2"); Limit = 120 },
	@{ Name = "race-start"; Args = @("-mode", "race", "-shot-at", "6"); Limit = 120 },
	@{ Name = "car-8s"; Args = @("-mode", "car", "-car", "GOLF", "-shot-at", "8"); Limit = 60 },
	@{ Name = "race-drive-10"; Args = @("-mode", "race", "-autodrive", "-shot-at", "10"); Limit = 180 },
	@{ Name = "race-drive"; Args = @("-mode", "race", "-autodrive", "-shot-at", "25"); Limit = 180 },
	@{ Name = "race-drive-45"; Args = @("-mode", "race", "-autodrive", "-shot-at", "45"); Limit = 180 },
	@{ Name = "race-drive-70"; Args = @("-mode", "race", "-autodrive", "-shot-at", "70"); Limit = 180 },
	@{ Name = "menu-race"; Args = @("-mode", "menu", "-keys", "accept,accept,accept", "-autodrive", "-shot-at", "20"); Limit = 180 },
	@{ Name = "track-walls"; Args = @("-mode", "track", "-track", "1102", "-walls", "-cam", "1478,-258,72,-139,-22", "-shot-at", "4"); Limit = 120 },
	@{ Name = "race-1102"; Args = @("-mode", "race", "-track", "1102", "-autodrive", "-shot-at", "40"); Limit = 180 }
)
$unknown = @($Only | Where-Object { $n = $_; -not ($runs | Where-Object { $_.Name -eq $n }) })
if ($unknown.Count) { throw "Unbekannte Läufe: $($unknown -join ', ') (bekannt: $(($runs | ForEach-Object { $_.Name }) -join ', '))" }
foreach ($r in $runs) {
	if ($Only.Count -and -not ($Only -contains $r.Name)) { continue }
	$bmp = Join-Path $out "$($r.Name).bmp"
	Remove-Item $bmp -ErrorAction SilentlyContinue
	$a = @("-data", $Game, "-mute") + $r.Args + @("-shot", $bmp)
	$t = Get-Date
	$p = Start-Process $exe -ArgumentList $a -PassThru
	if (-not $p.WaitForExit($r.Limit * 1000)) { $p.Kill(); Write-Host "$($r.Name): Zeitgrenze, abgebrochen" }
	Copy-Item (Join-Path $repo ".local/bin/nfsu.log") (Join-Path $out "$($r.Name).log") -Force
	$sec = [int]((Get-Date) - $t).TotalSeconds
	if (Test-Path $bmp) {
		$png = Join-Path $out "nfsu-$($r.Name).png"
		$img = [System.Drawing.Image]::FromFile($bmp)
		$img.Save($png, [System.Drawing.Imaging.ImageFormat]::Png)
		$img.Dispose()
		Remove-Item $bmp
		if ($Copy) {
			New-Item -ItemType Directory -Force $Copy | Out-Null
			Copy-Item $png (Join-Path $Copy "$stamp-nfsu-$($r.Name).png")
		}
		Write-Host "$($r.Name): Exit $($p.ExitCode), $sec s, $png"
	} else {
		Write-Host "$($r.Name): Exit $($p.ExitCode), $sec s, KEIN BILD"
	}
}
