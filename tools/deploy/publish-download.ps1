# PokoX download publisher.

#

# Builds (or takes) the Windows demo package and publishes it as the

# PokoX-Win64.zip asset of the GitHub release the portal links:

#   POKOX_DOWNLOAD_BASE_URL = https://github.com/RaftTheCrab/pokox/releases/latest/download

#

# Usage:

#   powershell -ExecutionPolicy Bypass -File tools\deploy\publish-download.ps1

#   powershell -ExecutionPolicy Bypass -File tools\deploy\publish-download.ps1 -ZipPath C:\path\PokoX-Win64.zip

#

# Requires: gh CLI logged in with write access to the repo; cmake + ninja and

# the MSVC BuildTools when building here.

param(

  [string]$ZipPath = "",

  [string]$Repo = "RaftTheCrab/pokox",

  [string]$ReleaseTag = "demo-win64",

  [string]$AssetName = "PokoX-Win64.zip"

)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)



if (-not $ZipPath) {

  # Locate the MSVC developer environment (Ninja needs cl.exe and its env).

  $vcvars = "C:\BuildTools\VC\Auxiliary\Build\vcvars64.bat"

  if (-not (Test-Path $vcvars)) {

    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"

    if (Test-Path $vswhere) {

      $vs = & $vswhere -latest -property installationPath

      if ($vs) { $vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat" }

    }

  }

  if (-not (Test-Path $vcvars)) { throw "vcvars64.bat not found; pass -ZipPath or run from a Developer Command Prompt." }



  $buildDir = Join-Path $repoRoot "build-publish"

  $sdlPkg = Join-Path $repoRoot "build-tmp\sdl-msvc-package"

  cmd /c "call ""$vcvars"" >nul 2>&1 && cmake -S ""$repoRoot"" -B ""$buildDir"" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DPOKO_WITH_SDL_PLATFORM=ON -DSDL3_DIR=""$sdlPkg"" && cmake --build ""$buildDir"" --target pokox_demo_window pokox pokox_host"

  if ($LASTEXITCODE -ne 0) { throw "cmake configure/build failed (exit $LASTEXITCODE)" }



  Push-Location $buildDir

  try {

    cpack -G ZIP

    if ($LASTEXITCODE -ne 0) { throw "cpack failed (exit $LASTEXITCODE)" }

  } finally { Pop-Location }

  $ZipPath = Join-Path $buildDir $AssetName

}



if (-not (Test-Path $ZipPath)) { throw "Package not found: $ZipPath" }

$zip = (Resolve-Path $ZipPath).Path



# Content sanity gate: the package must carry the launcher, the demo window,

# and the demo assets before it is published for download.

Add-Type -AssemblyName System.IO.Compression.FileSystem

$archive = [System.IO.Compression.ZipFile]::OpenRead($zip)

try { $names = @($archive.Entries | ForEach-Object { $_.FullName }) } finally { $archive.Dispose() }

$required = @(

  "pokox_demo_window.exe",

  "Play.bat",

  "assets/characters/Poko.pmes",

  "assets/arena_floor.pmes",

  "assets/goal_pad.pmes",

  "assets/pillar.pmes",

  "assets/scenes/arena_demo.pkx",

  "assets/rules/demo_arena_score.mute"

)

foreach ($r in $required) {

  if ($names -notcontains $r) { throw "Package content check failed: $zip is missing $r" }

}



$sha = (Get-FileHash $zip -Algorithm SHA256).Hash



# Reuse the rolling release when it exists, else create it. The portal links

# releases/latest/download, so the newest release carrying the asset wins.

$eap = $ErrorActionPreference
$ErrorActionPreference = "Continue"
gh release view $ReleaseTag --repo $Repo 2>$null | Out-Null
$viewExit = $LASTEXITCODE
if ($viewExit -ne 0) {

  gh release create $ReleaseTag --repo $Repo --title "PokoX Windows demo" --notes "Windows demo package ($AssetName). The portal download page links this release via releases/latest/download. Run tools/deploy/publish-download.ps1 to refresh the asset; it prints the current SHA256."

  if ($LASTEXITCODE -ne 0) { $ErrorActionPreference = $eap; throw "gh release create failed (exit $LASTEXITCODE)" }

}

gh release upload $ReleaseTag $zip --repo $Repo --clobber
if ($LASTEXITCODE -ne 0) { $ErrorActionPreference = $eap; throw "gh release upload failed (exit $LASTEXITCODE)" }
$ErrorActionPreference = $eap



Write-Host ""

Write-Host "Published $AssetName (sha256 $sha) to release '$ReleaseTag' in $Repo"

Write-Host "Set these environment values wherever the portal runs:"

Write-Host "  POKOX_DOWNLOAD_BASE_URL=https://github.com/$Repo/releases/latest/download"

Write-Host "  POKOX_WIN64_SHA256=$sha"

