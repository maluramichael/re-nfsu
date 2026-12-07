# Gemeinsame Hilfe der Werkzeuge. Einbinden mit:  . (Join-Path $PSScriptRoot "machine.ps1")
# Hauptarbeitsbaum eines Repos (bei Worktrees der Ordner, in dem das gemeinsame .git liegt).
function Get-MainWorktree([string]$Repo) {
	$common = (& git -C $Repo rev-parse --path-format=absolute --git-common-dir 2>$null)
	if ($common) { return Split-Path -Parent $common }
	return $Repo
}
