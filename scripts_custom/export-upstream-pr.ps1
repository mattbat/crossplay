<#
.SYNOPSIS
  Export a native C++ custom app from src/apps_custom/<App> onto a clean branch
  based on upstream CrossPlay (upstream/xteink) so you can propose it upstream
  via a Pull Request to ma-r-s/crossplay.

.DESCRIPTION
  Creates branch `upstream-pr/<App>` starting strictly from `upstream/xteink`
  (zero fork commits, zero fork OTA or workflow edits), copies
  `src/apps_custom/<App>/` into `src/apps_local/<App>/`, rewrites relative
  include paths that pointed into `apps_local`, and prints the exact checklist
  of remaining upstream CrossPlay hooks (Shelf.cpp, README.md, docs/buttons.md,
  site/index.html, host-tests).

.EXAMPLE
  .\scripts_custom\export-upstream-pr.cmd -App pomodoro2 -Shelf Apps -Title "POMODORO 2"
#>
[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)]
  [string]$App,

  [ValidateSet("Apps", "Games")]
  [string]$Shelf = "Apps",

  [string]$Title = "",

  [string]$SourceBranch = "custom"
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $repoRoot
try {
  if ($App -notmatch '^[a-z0-9_]+$') {
    throw "App slug '$App' must be lowercase alphanumeric/underscore (matching src/apps_local/<slug> convention)."
  }

  $dirty = git status --porcelain
  if ($dirty) {
    throw "Working tree has uncommitted changes. Commit or stash first before exporting an upstream PR branch."
  }

  $srcRel = "src/apps_custom/$App"
  $existsInSource = git ls-tree -d "$SourceBranch" -- "$srcRel"
  if (-not $existsInSource) {
    throw "Directory '$srcRel' was not found on branch '$SourceBranch'."
  }

  Write-Host "Fetching latest upstream/xteink from ma-r-s/crossplay ..."
  git fetch upstream xteink

  $branch = "upstream-pr/$App"
  Write-Host "Creating clean branch '$branch' from upstream/xteink ..."
  git checkout -B $branch upstream/xteink

  $destDir = Join-Path $repoRoot "src\apps_local\$App"
  if (Test-Path $destDir) {
    throw "Destination '$destDir' already exists on upstream/xteink. Pick a unique slug."
  }
  New-Item -ItemType Directory -Force -Path $destDir | Out-Null

  # Copy all tracked files under src/apps_custom/<App>/ from $SourceBranch
  $files = git ls-tree -r --name-only "$SourceBranch" -- "$srcRel"
  foreach ($f in $files) {
    $sub = $f.Substring($srcRel.Length + 1)
    $outPath = Join-Path $destDir ($sub -replace '/', '\')
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $outPath) | Out-Null
    $content = git show "${SourceBranch}:${f}"
    # Rewrite relative includes from src/apps_custom/<app>/ -> src/apps_local/<app>/
    $content = $content -replace '#include\s+"\.\./\.\./apps_local/', '#include "../'
    $content = $content -replace 'namespace\s+custom_apps', "namespace $App"
    [System.IO.File]::WriteAllText($outPath, ($content -join "`n") + "`n", [System.Text.UTF8Encoding]::new($false))
    Write-Host "  exported: src/apps_local/$App/$sub"
  }

  $displayTitle = if ($Title) { $Title.ToUpperInvariant() } else { $App.ToUpperInvariant() }
  $table = if ($Shelf -eq "Games") { "kGames" } else { "kApps" }

  Write-Host ""
  Write-Host "================================================================="
  Write-Host "Clean upstream PR branch '$branch' is ready (based on upstream/xteink)!"
  Write-Host "================================================================="
  Write-Host ""
  Write-Host "Next steps to prepare your PR for ma-r-s/crossplay:"
  Write-Host "  1. Wire your app into src/apps_local/Shelf.cpp ($table):"
  Write-Host "       {\"$displayTitle\", &icon_apps_32, &YourActivity::create},"
  Write-Host "     (and include your activity header at the top of Shelf.cpp)"
  Write-Host "  2. Update upstream's doc/site checks (enforced by CrossPlay CI):"
  Write-Host "       - README.md          (bump game/app count + add row under ### $Shelf)"
  Write-Host "       - docs/buttons.md    (update button census if your app reads buttons)"
  Write-Host "       - site/index.html    (add <article class=\"card\"> + 480x800 PNG in site/assets/shots/$App.png)"
  Write-Host "       - host-tests/$App/   (add freestanding unit tests if applicable)"
  Write-Host "  3. Format & test, then push and open a PR against ma-r-s/crossplay:xteink:"
  Write-Host "       git add -A && git commit -m \"feat($App): add $displayTitle\""
  Write-Host "       git push -u origin $branch"
  Write-Host "       gh pr create --repo ma-r-s/crossplay --base xteink --head mattbat:$branch"
  Write-Host ""
  Write-Host "When done, switch back to your fork branch with: git checkout custom"
} finally {
  Pop-Location
}
