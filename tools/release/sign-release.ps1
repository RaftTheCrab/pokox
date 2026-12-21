<#
# PokoX release-cut signing (operator machine only).
#
# Downloads the artifacts the release-cut workflow attached, verifies the ZIP
# against SHA256SUMS, signs the ZIP with the minisign-compatible release key,
# SELF-CHECKS the signature against the COMMITTED public key
# (tools/release/pokox-release.pub), and uploads the .minisig back to the
# release. The private key never leaves this machine; CI never signs.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File tools\release\sign-release.ps1
#   powershell -ExecutionPolicy Bypass -File tools\release\sign-release.ps1 -ReleaseTag v1.0.0-rc1
#
# Requires: gh CLI (logged in, repo write), minisign on PATH, and the release
# key bootstrapped once via tools\release\keygen.ps1.
#>
param(
  [string]$ReleaseTag = "demo-win64",
  [string]$AssetName = "PokoX-Win64.zip",
  [string]$Repo = "RaftTheCrab/pokox",
  [string]$KeyFile = (Join-Path $env:USERPROFILE ".poko-release\pokox-release.key"),
  # Defaults to the COMMITTED public key — the self-check proves the
  # signature verifies against exactly what clients will trust.
  [string]$PubKey = ""
)

$ErrorActionPreference = "Stop"
if (-not $PubKey) {
  $repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
  $PubKey = Join-Path $repoRoot "tools\release\pokox-release.pub"
}

# --- Preflight -------------------------------------------------------------
if (-not (Get-Command minisign -ErrorAction SilentlyContinue)) {
  throw "minisign not found on PATH. Install it from https://jedisct1.github.io/minisign/."
}
if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { throw "gh CLI not found on PATH." }
if (-not (Test-Path $KeyFile)) {
  throw "release key not found: $KeyFile. Bootstrap it once with tools\release\keygen.ps1."
}
if (-not (Test-Path $PubKey)) { throw "committed public key not found: $PubKey" }
$pubText = (Get-Content $PubKey) -join "`n"
if ($pubText -match "PLACEHOLDER") {
  throw "the committed public key is still the PLACEHOLDER. Run tools\release\keygen.ps1 first and commit the real public key."
}

# --- Download --------------------------------------------------------------
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("pokox-sign-" + [guid]::NewGuid().ToString("N").Substring(0, 8))
New-Item -ItemType Directory -Force -Path $work | Out-Null
try {
  gh release download $ReleaseTag --repo $Repo -p $AssetName -p SHA256SUMS -D $work
  if ($LASTEXITCODE -ne 0) { throw "gh release download failed (exit $LASTEXITCODE)" }

  $zip = Join-Path $work $AssetName
  $sums = Join-Path $work "SHA256SUMS"
  if (-not (Test-Path $zip)) { throw "release $ReleaseTag carries no $AssetName — run the release-cut workflow first" }
  if (-not (Test-Path $sums)) { throw "release $ReleaseTag carries no SHA256SUMS — run the release-cut workflow first" }

  # --- Checksum self-check -------------------------------------------------
  $expected = $null
  foreach ($line in Get-Content $sums) {
    if ($line -match "^\s*([0-9a-fA-F]{64})\s+\*?$([regex]::Escape($AssetName))\s*$") { $expected = $Matches[1].ToLower() }
  }
  if (-not $expected) { throw "SHA256SUMS has no entry for $AssetName" }
  $actual = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
  if ($actual -ne $expected) { throw "checksum mismatch for $AssetName : SHA256SUMS says $expected, file is $actual" }
  Write-Host "Checksum verified: $AssetName = $actual"

  # --- Sign (private key, this machine only) --------------------------------
  minisign -Sm $zip -s $KeyFile
  if ($LASTEXITCODE -ne 0) { throw "minisign signing failed (exit $LASTEXITCODE)" }
  $sigFile = "$zip.minisig"

  # --- Signature self-check against the committed public key ---------------
  # Fresh verification directory: only the committed .pub is trusted here.
  minisign -V -p $PubKey -m $zip
  if ($LASTEXITCODE -ne 0) { throw "SELF-CHECK FAILED: the signature does not verify against the committed public key $PubKey — do not publish" }
  Write-Host "Self-check passed: signature verifies against $PubKey"

  # --- Publish the signature ------------------------------------------------
  gh release upload $ReleaseTag $sigFile --repo $Repo --clobber
  if ($LASTEXITCODE -ne 0) { throw "gh release upload failed (exit $LASTEXITCODE)" }

  $sigBase64 = (Get-Content $sigFile | Where-Object { $_ -and $_ -notmatch "^untrusted comment:" }) -join ""
  Write-Host ""
  Write-Host "Signed $AssetName on release '$ReleaseTag' in $Repo; uploaded $AssetName.minisig."
  Write-Host "Set these environment values wherever the portal runs:"
  Write-Host "  POKOX_WIN64_SHA256=$actual"
  Write-Host "  POKOX_WIN64_SIGNATURE=$sigBase64"
} finally {
  Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
