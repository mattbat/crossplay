<#
.SYNOPSIS
  Sync this fork with upstream ma-r-s/crossplay while keeping custom apps isolated.

.DESCRIPTION
  Branch discipline:
    xteink  - Clean mirror of upstream/xteink (fast-forward only; never commit here).
    custom  - Your branch with src/apps_custom/ and the 2-line Shelf.cpp seam.

  Without -Apply, fetches upstream and prints incoming commits (makes no local changes).
  With -Apply, fast-forwards xteink, pushes xteink to origin, merges xteink into custom,
  and updates git submodules.
#>
[CmdletBinding()]
param(
  [switch]$Apply,
  [string]$UpstreamRemote = "upstream",
  [string]$OriginRemote = "origin",
  [string]$MirrorBranch = "xteink",
  [string]$CustomBranch = "custom"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $repoRoot
try {
  git fetch $UpstreamRemote $MirrorBranch --tags
  if ($LASTEXITCODE -ne 0) { throw "git fetch failed." }

  $aheadCount = (git rev-list --count "$MirrorBranch..$UpstreamRemote/$MirrorBranch").Trim()
  if ($aheadCount -eq "0") {
    Write-Host "Already up to date with $UpstreamRemote/$MirrorBranch."
    return
  }

  Write-Host "$aheadCount new commit(s) on $UpstreamRemote/${MirrorBranch}:"
  git log --oneline "$MirrorBranch..$UpstreamRemote/$MirrorBranch"

  Write-Host "`nFiles changed upstream that overlap with your custom diff:"
  $upstreamFiles = git diff --name-only "$MirrorBranch..$UpstreamRemote/$MirrorBranch"
  $customFiles = git diff --name-only "$MirrorBranch..$CustomBranch"
  $overlap = @($upstreamFiles | Where-Object { $customFiles -contains $_ })
  if ($overlap.Count -eq 0) {
    Write-Host "  (none - expected clean merge)"
  } else {
    $overlap | ForEach-Object { Write-Host "  $_" }
  }

  if (-not $Apply) {
    Write-Host "`nDry run only. Run with -Apply to update '$MirrorBranch' and merge into '$CustomBranch'."
    return
  }

  $dirty = git status --porcelain --ignore-submodules=untracked
  if ($dirty) {
    throw "Working tree has uncommitted changes. Commit or stash them before running with -Apply."
  }

  $originalBranch = (git rev-parse --abbrev-ref HEAD).Trim()

  git checkout $MirrorBranch
  if ($LASTEXITCODE -ne 0) { throw "Failed to checkout $MirrorBranch." }

  git merge --ff-only "$UpstreamRemote/$MirrorBranch"
  if ($LASTEXITCODE -ne 0) { throw "Fast-forward of $MirrorBranch failed; it may have local commits." }

  git push $OriginRemote $MirrorBranch
  if ($LASTEXITCODE -ne 0) { throw "Failed to push $MirrorBranch to $OriginRemote." }

  git checkout $CustomBranch
  if ($LASTEXITCODE -ne 0) { throw "Failed to checkout $CustomBranch." }

  git merge $MirrorBranch
  if ($LASTEXITCODE -ne 0) {
    Write-Warning "Merge conflicts detected. Resolve them, run 'git commit', then 'git submodule update --init --recursive'."
    exit 1
  }

  git submodule update --init --recursive
  if ($LASTEXITCODE -ne 0) { throw "Submodule update failed." }

  if ($originalBranch -ne $CustomBranch -and $originalBranch -ne $MirrorBranch) {
    Write-Host "Left on '$CustomBranch' (was on '$originalBranch')."
  }

  Write-Host "`nSynced '$CustomBranch' with $UpstreamRemote/$MirrorBranch."
} finally {
  Pop-Location
}
