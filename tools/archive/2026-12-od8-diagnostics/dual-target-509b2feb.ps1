# Verification harness: Windows x64 + physical Android arm64 G1/G2 legs.
# Writes only under artifacts/dual-target-509b2feb/. No source changes, no rebuild of the Windows tree.
$ErrorActionPreference = "Continue"
Set-Location (Join-Path $PSScriptRoot "..\..")
$out = "artifacts\dual-target-509b2feb"
New-Item -ItemType Directory -Force -Path $out | Out-Null
$headStart = (git rev-parse HEAD).Trim()
"head_start=$headStart start=$(Get-Date -Format o)" | Set-Content "$out\run.txt"
python tools\targets\run_dual_target_tests.py --skip-build --windows-build build-verify-509b2feb --out $out --ticks 10000 *> "$out\runner.log"
$code = $LASTEXITCODE
$headEnd = (git rev-parse HEAD).Trim()
"runner_exit=$code head_end=$headEnd end=$(Get-Date -Format o)" | Add-Content "$out\run.txt"
Get-Content "$out\run.txt"
Get-Content "$out\runner.log"
