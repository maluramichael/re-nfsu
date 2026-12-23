# Draws the title picture of the launcher (launcher/art/title.png): our own drawing, no art of the game. A night street
# with a city, light trails and a coupe from behind with neon under it. The main thing stands in the middle (the front of
# the box is cropped to portrait when it opens), the top stays calm for the name, nothing matters bottom right (Play).
#   pwsh -File tools/make-title.ps1 [-Out launcher/art/title.png]
# The result is checked in, so the build does not depend on the machine.
param([string]$Out = "")
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing
if (-not $Out) { $Out = Join-Path (Split-Path -Parent $PSScriptRoot) "launcher/art/title.png" }

$W = 720; $H = 860
$bmp = [System.Drawing.Bitmap]::new($W, $H, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
$rnd = [System.Random]::new(5899)

function Color([int]$a, [int]$r, [int]$gr, [int]$b) { [System.Drawing.Color]::FromArgb($a, $r, $gr, $b) }
function Brush($c) { [System.Drawing.SolidBrush]::new($c) }
function Points([double[]]$xy) {
	$p = [System.Drawing.PointF[]]::new($xy.Length / 2)
	for ($i = 0; $i -lt $p.Length; $i++) { $p[$i] = [System.Drawing.PointF]::new($xy[2 * $i], $xy[2 * $i + 1]) }
	return , $p
}
function Fill($c, [double[]]$xy) { $g.FillPolygon((Brush $c), (Points $xy)) }
function Vertical([double]$top, [double]$bottom, $from, $to) {
	[System.Drawing.Drawing2D.LinearGradientBrush]::new([System.Drawing.PointF]::new(0, $top - 1),
		[System.Drawing.PointF]::new(0, $bottom + 1), $from, $to)
}
# A soft round light: the colour in the middle, nothing at the edge.
function Glow([double]$cx, [double]$cy, [double]$rx, [double]$ry, $c) {
	$path = [System.Drawing.Drawing2D.GraphicsPath]::new()
	$path.AddEllipse($cx - $rx, $cy - $ry, 2 * $rx, 2 * $ry)
	$b = [System.Drawing.Drawing2D.PathGradientBrush]::new($path)
	$b.CenterColor = $c
	$b.SurroundColors = [System.Drawing.Color[]]@((Color 0 $c.R $c.G $c.B))
	$g.FillPath($b, $path)
}

$horizon = 500
# sky
$g.FillRectangle((Vertical 0 $horizon (Color 255 8 10 24) (Color 255 46 28 82)), 0, 0, $W, $horizon)
Glow 360 $horizon 520 190 (Color 150 190 60 190)
# two rows of towers
foreach ($row in @(@{ base = 470; min = 90; max = 230; body = (Color 255 26 22 56); lit = 90 },
		@{ base = $horizon; min = 40; max = 170; body = (Color 255 13 14 34); lit = 170 })) {
	$x = -20
	while ($x -lt $W) {
		$bw = $rnd.Next(44, 92); $bh = $rnd.Next($row.min, $row.max)
		if ($x -gt 190 -and $x -lt 450) { $bh = [int]($bh * 0.6) }
		$g.FillRectangle((Brush $row.body), $x, $row.base - $bh, $bw, $bh)
		for ($wy = $row.base - $bh + 8; $wy -lt $row.base - 10; $wy += 13) {
			for ($wx = $x + 7; $wx -lt $x + $bw - 9; $wx += 11) {
				if ($rnd.Next(100) -lt 24) {
					$tone = if ($rnd.Next(4) -eq 0) { Color $row.lit 90 220 255 } else { Color $row.lit 255 206 120 }
					$g.FillRectangle((Brush $tone), $wx, $wy, 5, 6)
				}
			}
		}
		$x += $bw + $rnd.Next(2, 9)
	}
}
# neon signs
foreach ($s in @(@(70, 372, 8, 86, 53, 200, 255), @(628, 338, 8, 110, 255, 70, 170), @(128, 430, 46, 7, 255, 190, 40),
		@(538, 418, 58, 7, 53, 200, 255))) {
	Glow ($s[0] + $s[2] / 2) ($s[1] + $s[3] / 2) ($s[2] + 26) ($s[3] * 0.5 + 30) (Color 110 $s[4] $s[5] $s[6])
	$g.FillRectangle((Brush (Color 255 $s[4] $s[5] $s[6])), $s[0], $s[1], $s[2], $s[3])
}
# road, wet asphalt
$g.FillRectangle((Vertical $horizon $H (Color 255 24 20 48) (Color 255 7 8 16)), 0, $horizon, $W, $H - $horizon)
foreach ($i in 0..90) {
	$y = $rnd.Next($horizon + 4, $H); $len = $rnd.Next(10, 70)
	$g.FillRectangle((Brush (Color ($rnd.Next(10, 38)) 150 170 255)), $rnd.Next(-20, $W), $y, $len, 2)
}
# light trails towards the horizon
foreach ($t in @(@(-60, 700, 60, 255, 60, 90), @(-60, 770, 34, 255, 140, 40), @(780, 690, 60, 53, 200, 255),
		@(780, 765, 30, 150, 240, 255), @(60, 880, 26, 255, 60, 90), @(660, 880, 26, 53, 200, 255))) {
	Fill (Color 70 $t[3] $t[4] $t[5]) @(360, $horizon, $t[0], ($t[1] - $t[2]), $t[0], ($t[1] + $t[2]))
	Fill (Color 190 $t[3] $t[4] $t[5]) @(360, $horizon, $t[0], ($t[1] - $t[2] / 7), $t[0], ($t[1] + $t[2] / 7))
}

# --- the car from behind, middle of the picture ---
Glow 360 690 310 62 (Color 235 40 190 255)     # underglow
Glow 360 694 200 30 (Color 255 190 250 255)
Fill (Color 235 3 4 9) @(150, 668, 570, 668, 548, 694, 172, 694)  # shadow
# tyres
foreach ($x in 140, 508) { $g.FillRectangle((Brush (Color 255 6 7 12)), $x, 594, 72, 88) }
# body
$body = Vertical 520 668 (Color 255 40 92 176) (Color 255 10 22 62)
$g.FillPolygon($body, (Points @(134, 598, 150, 556, 204, 532, 516, 532, 570, 556, 586, 598, 578, 656, 540, 668,
			180, 668, 142, 656)))
# cabin and rear window
Fill (Color 255 22 52 112) @(208, 534, 260, 448, 300, 430, 420, 430, 460, 448, 512, 534)
Fill (Color 255 9 14 30) @(232, 526, 272, 456, 306, 443, 414, 443, 448, 456, 488, 526)
Fill (Color 70 120 190 255) @(246, 522, 284, 458, 322, 450, 268, 522)
# wing
$g.FillRectangle((Brush (Color 255 7 9 20)), 228, 506, 12, 34); $g.FillRectangle((Brush (Color 255 7 9 20)), 480, 506, 12, 34)
Fill (Color 255 12 22 52) @(164, 494, 556, 494, 548, 512, 172, 512)
Fill (Color 255 110 200 255) @(166, 494, 554, 494, 553, 498, 167, 498)
# edge light along the shoulders
$pen = [System.Drawing.Pen]::new((Color 220 140 215 255), 3)
$g.DrawLines($pen, (Points @(150, 556, 204, 533, 516, 533, 570, 556)))
# tail lights
foreach ($cx in 204, 516) {
	Glow $cx 576 92 40 (Color 210 255 30 40)
	Fill (Color 255 255 52 52) @(($cx - 46), 564, ($cx + 46), 564, ($cx + 38), 588, ($cx - 38), 588)
	Fill (Color 255 255 196 170) @(($cx - 30), 569, ($cx + 30), 569, ($cx + 27), 575, ($cx - 27), 575)
}
# number plate and diffuser with exhausts
$g.FillRectangle((Brush (Color 255 225 234 245)), 306, 566, 108, 34)
$fmt = [System.Drawing.StringFormat]::new(); $fmt.Alignment = "Center"; $fmt.LineAlignment = "Center"
$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
$g.DrawString("RE-NFSU", [System.Drawing.Font]::new("Arial", 17, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel),
	(Brush (Color 255 16 22 38)), [System.Drawing.RectangleF]::new(306, 567, 108, 34), $fmt)
Fill (Color 255 7 9 18) @(186, 622, 534, 622, 516, 666, 204, 666)
foreach ($x in 228, 262, 432, 466) {
	$g.FillEllipse((Brush (Color 255 150 165 190)), $x, 634, 28, 22)
	$g.FillEllipse((Brush (Color 255 10 10 16)), $x + 5, 638, 18, 14)
}
# a calmer top for the name
$g.FillRectangle((Vertical 0 260 (Color 210 4 5 14) (Color 0 4 5 14)), 0, 0, $W, 260)

$g.Dispose()
New-Item -ItemType Directory -Force (Split-Path -Parent $Out) | Out-Null
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
Write-Host "written: $Out"
