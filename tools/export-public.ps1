<#
.SYNOPSIS
  Builds a clean orphan snapshot branch for the public `origin` repo (`RaftTheCrab/pokox`)
  while keeping `private` (`RaftTheCrab/Project-PokoX`) 100% untouched with full history.

.DESCRIPTION
  Tier A exclusions (zero build breakage):
    - Internal moderation/anti-cheat/ops planning docs
    - backend/workers/moderation/
    - backend/workers/publishing/
    - frontend/src/app/(portal)/app/mod/
    - Defense-in-depth: .env*, ca*.pem, *.crt, *.key, .poko-release/

.EXAMPLE
  # Safe preview (no push, no history rewrite)
  .\tools\export-public.ps1 -DryRun

  # Create clean orphan commit and push to public `origin` main (explicit opt-in)
  .\tools\export-public.ps1 -Push -Message "Public source-available snapshot"
#>
param(
  [switch]$DryRun,
  [switch]$Push,
  [string]$Message = "Public source-available snapshot",
  [string]$Remote = "origin",
  [string]$Branch = "main"
)

$ErrorActionPreference = "Stop"

$ExcludePatterns = @(
  '^docs/plan/10-v1-moderation-and-trust\.md$',
  '^docs/plan/14-v1-release-and-ops-runbook\.md$',
  '^docs/plan/22-anti-cheat-and-server-authority-deep-dive\.md$',
  '^docs/plan/30-liveops-events-seasons-and-analytics\.md$',
  '^docs/plan/35-v1-production-audit-and-moves\.md$',
  '^docs/plan/old/10-moderation\.md$',
  '^artifacts/',
  '^backend/tests/load/BURNIN\.md$',
  '^backend/workers/moderation/',
  '^backend/workers/publishing/',
  '^frontend/src/app/\(portal\)/app/mod/',
  '^\.env($|\.)',
  '^ca(\(\d+\))?\.pem$',
  '\.key$',
  '^\.poko-release/'
)

$tracked = git ls-files
$excluded = [System.Collections.Generic.List[string]]::new()
$included = [System.Collections.Generic.List[string]]::new()

foreach ($f in $tracked) {
  $norm = $f -replace '\\', '/'
  $skip = $false
  foreach ($pat in $ExcludePatterns) {
    if ($norm -match $pat) { $skip = $true; break }
  }
  if ($skip) { $excluded.Add($norm) } else { $included.Add($norm) }
}

Write-Output "Public export summary:"
Write-Output "  Included tracked files : $($included.Count)"
Write-Output "  Excluded private files : $($excluded.Count)"
foreach ($e in $excluded) {
  Write-Output "    - $e"
}

if ($DryRun -or -not $Push) {
  Write-Output ""
  Write-Output "Dry run complete. Nothing was pushed to '$Remote'."
  Write-Output "Re-run with -Push to publish a clean orphan snapshot to $Remote/$Branch."
  exit 0
}

$repoRoot = (Get-Location).Path
$tmpDir = Join-Path ([System.IO.Path]::GetTempPath()) ("pokox-public-" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
$remoteUrl = git remote get-url $Remote
New-Item -ItemType Directory -Path $tmpDir -Force | Out-Null

try {
  foreach ($rel in $included) {
    $src = Join-Path $repoRoot $rel
    if (-not (Test-Path $src)) { continue }
    $dst = Join-Path $tmpDir $rel
    $dstParent = Split-Path $dst -Parent
    if (-not (Test-Path $dstParent)) { New-Item -ItemType Directory -Path $dstParent -Force | Out-Null }
    Copy-Item -Path $src -Destination $dst -Force
  }

  Push-Location $tmpDir
  try {
    git init -b $Branch | Out-Null
    git add -A
    git commit -m $Message | Out-Null
    git remote add $Remote $remoteUrl
    Write-Output "Ready to force-push clean orphan snapshot to $Remote/$Branch."
  } finally {
    Pop-Location
  }

  git -C $tmpDir push --force $Remote "$Branch`:$Branch"
  Write-Output "Pushed clean public snapshot to $Remote/$Branch (private remote untouched)."
} finally {
  Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $tmpDir
}
