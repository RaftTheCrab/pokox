<#
# PokoX release-key bootstrap (one time, operator machine only).
#
# Generates the minisign-compatible Ed25519 keypair used to sign release
# artifacts. The SECRET key lives only in the operator's profile directory —
# never in git, never in CI. The PUBLIC key is committed to
# tools/release/pokox-release.pub so clients and the portal can verify.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File tools\release\keygen.ps1
#
# Requires: minisign (https://jedisct1.github.io/minisign/) on PATH.
#>
param(
  [string]$KeyDir = (Join-Path $env:USERPROFILE ".poko-release"),
  [string]$Repo = "RaftTheCrab/pokox"
)

$ErrorActionPreference = "Stop"

if (-not (Get-Command minisign -ErrorAction SilentlyContinue)) {
  throw "minisign not found on PATH. Install it from https://jedisct1.github.io/minisign/ first."
}

if (Test-Path (Join-Path $KeyDir "pokox-release.key")) {
  throw "release key already exists at $KeyDir\pokox-release.key — refusing to overwrite. Back it up (its loss past the first signed release is unrecoverable) or delete it deliberately first."
}

New-Item -ItemType Directory -Force -Path $KeyDir | Out-Null

$pub = Join-Path $KeyDir "pokox-release.pub"
$key = Join-Path $KeyDir "pokox-release.key"
minisign -G -p $pub -s $key
if ($LASTEXITCODE -ne 0) { throw "minisign keygen failed (exit $LASTEXITCODE)" }

Write-Host ""
Write-Host "Keypair generated:"
Write-Host "  secret key (KEEP, back up offline): $key"
Write-Host "  public key (commit):                $pub"
Write-Host ""
Write-Host "Finish the bootstrap:"
Write-Host ("  1. Replace tools/release/pokox-release.pub in $Repo with:")
Get-Content $pub | ForEach-Object { Write-Host "       $_" }
Write-Host "  2. Commit that change; it is public material."
Write-Host "  3. Back the secret key up offline (its loss past the first signed release is unrecoverable)."
Write-Host "  4. Never commit the secret key or copy it to CI."
