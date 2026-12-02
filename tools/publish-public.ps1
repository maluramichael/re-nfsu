# Spiegelt den aktuellen Stand als bereinigte, eigene History in ein öffentliches Repo.
#   pwsh -File tools/publish-public.ps1 [-DryRun] [-Message "..."]
#
# Das private Repo behält seine volle History. Öffentlich gibt es je Aufruf genau einen Commit
# "Snapshot <datum>", dessen Baum der Baum von HEAD ist, abzüglich der Pfade aus tools/public/exclude.txt.
# Vorher sucht git grep im bereinigten Baum nach den Mustern aus tools/public/deny.txt (private Adressen,
# Rechnernamen, Pfade), in Inhalten und in Dateinamen; jeder Treffer bricht ab. deny.txt selbst ist ausgeschlossen.
# Ausnahmen je Muster: hinter dem Muster folgen nach " !" Pfade, für die es nicht gilt (z. B. LICENSE mit dem
# Namen des Rechteinhabers), mehrere durch Leerzeichen getrennt.
# Remote, Name und Mail für die öffentlichen Commits stehen in .local/machine.json:
#   "public_remote": "github", "public_name": "...", "public_email": "<id>+<login>@users.noreply.github.com"
# -DryRun baut den Commit, zeigt die Dateiliste und pusht nicht.
param([switch]$DryRun, [string]$Message = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "machine.ps1")
$cfg = Get-MachineConfig $repo
Push-Location $repo
try {
	if (git status --porcelain --untracked-files=no) { throw "Arbeitsbaum nicht sauber: erst committen" }
	$lines = { param($f) Get-Content (Join-Path $PSScriptRoot "public/$f") | Where-Object { $_.Trim() -and -not $_.StartsWith("#") } }
	$exclude = & $lines "exclude.txt"
	$deny = & $lines "deny.txt"

	# Eigener Index, damit der echte Index unberührt bleibt.
	$index = Join-Path $repo ".local/public.index"
	$env:GIT_INDEX_FILE = $index
	try {
		git read-tree HEAD
		foreach ($e in $exclude) { git rm --cached -r -q --ignore-unmatch -- $e | Out-Null }
		$fileList = @(git -c core.quotepath=off ls-files)
		$hits = @()
		foreach ($line in $deny) {
			$d, $allowed = $line -split " !", 2
			$d = $d.Trim()
			$skip = @(if ($allowed) { $allowed.Trim() -split "\s+" })
			$grepArgs = @("grep", "--cached", "-n", "-I", "-i", "-E", "-e", $d, "--", ".")
			foreach ($s in $skip) { $grepArgs += ":(exclude)$s" }
			$hits += @(& git @grepArgs)
			$hits += @($fileList | Where-Object { $_ -match "(?i)$d" -and $skip -notcontains $_ } | ForEach-Object { "Dateiname: $_ ($d)" })
		}
		$hits = @($hits | Where-Object { $_ } | Sort-Object -Unique)
		if ($hits.Count) {
			$hits | Select-Object -First 40 | ForEach-Object { Write-Host "  $_" }
			throw "private Angaben im öffentlichen Baum ($($hits.Count) Treffer), nichts veröffentlicht"
		}
		$tree = (git write-tree).Trim()
		$files = $fileList.Count
	}
	finally {
		Remove-Item Env:GIT_INDEX_FILE
		Remove-Item $index -ErrorAction SilentlyContinue
	}
	Write-Host "Sperrliste: 0 Treffer ($($deny.Count) Muster)"

	$remote = $cfg.public_remote
	$parent = $null
	if ((git remote) -contains $remote) {
		git fetch -q $remote 2>$null
		$parent = (git rev-parse -q --verify "refs/remotes/$remote/master" 2>$null)
	} elseif (-not $DryRun) { throw "Remote '$remote' fehlt" }
	if ($parent -and (git rev-parse "$parent^{tree}").Trim() -eq $tree) { Write-Host "öffentlicher Stand ist aktuell"; return }

	if (-not $Message) { $Message = "Snapshot $(Get-Date -Format 'yyyy-MM-dd')" }
	$env:GIT_AUTHOR_NAME = $cfg.public_name; $env:GIT_AUTHOR_EMAIL = $cfg.public_email
	$env:GIT_COMMITTER_NAME = $cfg.public_name; $env:GIT_COMMITTER_EMAIL = $cfg.public_email
	$commitArgs = @("commit-tree", $tree, "-m", $Message)
	if ($parent) { $commitArgs += @("-p", $parent.Trim()) }
	$commit = (& git @commitArgs).Trim()
	Write-Host "bereinigter Commit $commit mit $files Dateien (Baum $tree)"
	if ($DryRun) {
		$fileList | ForEach-Object { Write-Host "  $_" }
		Write-Host "Probelauf: nicht gepusht"
		return
	}
	git push $remote "${commit}:refs/heads/master"
	if ($LASTEXITCODE -ne 0) { throw "Push nach $remote fehlgeschlagen" }
}
finally {
	foreach ($v in "GIT_AUTHOR_NAME", "GIT_AUTHOR_EMAIL", "GIT_COMMITTER_NAME", "GIT_COMMITTER_EMAIL") { Remove-Item "Env:$v" -ErrorAction SilentlyContinue }
	Pop-Location
}
