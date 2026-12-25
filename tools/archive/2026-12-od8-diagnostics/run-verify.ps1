$ErrorActionPreference = "Continue"
Set-Location "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
git log --oneline -1
"=== BUILD ==="
cmake --build build-msvc 2>&1 | Select-Object -Last 4
"BUILD_EXIT=$LASTEXITCODE"
if ($LASTEXITCODE -ne 0) { exit 1 }
"=== CTEST ==="
ctest --test-dir build-msvc --output-on-failure 2>&1 | Select-Object -Last 8
"CTEST_EXIT=$LASTEXITCODE"
if ($LASTEXITCODE -ne 0) { exit 2 }
"=== LIVE DEMO ==="
$demo = Get-Item build-msvc\pokox_ws_client.exe
"demo built: $($demo.LastWriteTime)"
$out = & $demo.FullName 2>&1
"DEMO_EXIT=$LASTEXITCODE"
$out | Select-Object -First 30
"VERIFY-DONE"
