# Build and run ctest targets in build-msvc-asan with the MSVC 14.44 toolchain.
# Usage: pwsh -File tools/msvc/asan-run.ps1 -Targets a,b,c -Regex "a|b|c"
param(
  [Parameter(Mandatory = $true)][string[]]$Targets,
  [Parameter(Mandatory = $true)][string]$Regex,
  [string]$BuildDir = "build-msvc-asan"
)
$ErrorActionPreference = "Continue"
$MSVC = "C:\BuildTools\VC\Tools\MSVC\14.44.35207"
$SDK  = "C:\Program Files (x86)\Windows Kits\10"
$SDKV = "10.0.26100.0"
$env:PATH    = "$MSVC\bin\Hostx64\x64;$SDK\bin\$SDKV\x64;$env:LOCALAPPDATA\Microsoft\WinGet\Links;$env:PATH"
$env:INCLUDE = "$MSVC\include;$SDK\Include\$SDKV\ucrt;$SDK\Include\$SDKV\um;$SDK\Include\$SDKV\shared;$SDK\Include\$SDKV\winrt"
$env:LIB     = "$MSVC\lib\x64;$SDK\Lib\$SDKV\ucrt\x64;$SDK\Lib\$SDKV\um\x64"
$env:LIBPATH = $env:LIB
$env:ASAN_OPTIONS = "detect_leaks=0"
Set-Location (Join-Path $PSScriptRoot "..\..")
$args = @("--build", $BuildDir, "-j", "12")
foreach ($t in $Targets) { $args += @("--target", $t) }
& cmake @args
if ($LASTEXITCODE -ne 0) { Write-Output "BUILD_FAILED exit=$LASTEXITCODE"; exit $LASTEXITCODE }
& ctest --test-dir $BuildDir -R $Regex --output-on-failure -V
Write-Output "CTEST_EXIT=$LASTEXITCODE"
exit $LASTEXITCODE
