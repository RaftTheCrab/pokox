# Rebuild soak_probe from current source against build-msvc, then run the baseline soak profile.
param(
  [string]$Build = "build-msvc",
  [int]$UdpPort = 19781,
  [int]$WsPort = 19782,
  [int]$JoinCycles = 100,
  [int]$ReconnectCycles = 100,
  [int]$SteadySeconds = 60,
  [int]$GapMs = 50,
  [string]$Tag = "current",
  [int]$TimeoutSec = 300
)
$ErrorActionPreference = "Continue"
Set-Location (Join-Path $PSScriptRoot "..\..")
$out = "artifacts\soak-current"
New-Item -ItemType Directory -Force -Path $out | Out-Null

# --- build probe from current source against current build tree ---
cmd /c '"C:\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1 && cl /nologo /std:c++20 /EHsc /MDd /Od /Zi /W3 /D_ITERATOR_DEBUG_LEVEL=0 /I client\windows\net\control\include /I server\net\include /I server\host\include /I server\authority\include /I server\identity\include /I server\matchmaker\include /I engine\foundation\include tools\verify\soak_probe.cpp build-msvc\poko_client_control.lib ws2_32.lib /Fe:artifacts\soak-current\soak_probe.exe /Fo:artifacts\soak-current\ > artifacts\soak-current\build.log 2>&1'
"build_exit=$LASTEXITCODE" | Set-Content "$PSScriptRoot\..\..\$out\build-result.txt"
if ($LASTEXITCODE -ne 0) { Write-Output "SOAK-BUILD-FAILED"; Get-Content "$out\build.log" | Select-Object -Last 20; exit 1 }
Write-Output "SOAK-BUILD-OK"

# --- run soak (same profile as baseline run-soak-0f34ae74.ps1) ---
$p = "$out\$Tag"
Remove-Item "$p.probe.out","$p.probe.err","$p.host.out","$p.host.err","$p.run.txt" -ErrorAction SilentlyContinue
"head_start=$((git rev-parse HEAD).Trim())" | Set-Content "$p.run.txt"
"start=$(Get-Date -Format o) gap_ms=$GapMs join=$JoinCycles reconnect=$ReconnectCycles steady_s=$SteadySeconds" | Add-Content "$p.run.txt"
$hostProc = $null
try {
  $hostProc = Start-Process -FilePath "$Build\pokox_host.exe" -ArgumentList "--port $UdpPort --ws-port $WsPort --tick-hz 30 --secret verify-dev-secret" -WindowStyle Hidden -PassThru -RedirectStandardOutput "$p.host.out" -RedirectStandardError "$p.host.err"
  Start-Sleep -Seconds 2
  "host_pid=$($hostProc.Id) host_alive_before_probe=$(-not $hostProc.HasExited)" | Add-Content "$p.run.txt"
  $probe = Start-Process -FilePath "$out\soak_probe.exe" -ArgumentList "$WsPort $JoinCycles $ReconnectCycles $SteadySeconds $GapMs" -WindowStyle Hidden -PassThru -RedirectStandardOutput "$p.probe.out" -RedirectStandardError "$p.probe.err"
  $null = $probe.Handle
  if ($probe.WaitForExit($TimeoutSec * 1000)) {
    $probe.WaitForExit()
    "probe_exit=$($probe.ExitCode)" | Add-Content "$p.run.txt"
  } else {
    $probe.Kill()
    "probe_exit=KILLED_TIMEOUT_${TimeoutSec}s" | Add-Content "$p.run.txt"
  }
  $hostProc.Refresh()
  "host_alive_after_probe=$(-not $hostProc.HasExited)" | Add-Content "$p.run.txt"
  if (-not $hostProc.HasExited) { "host_working_set_mb=$([int]($hostProc.WorkingSet64/1MB))" | Add-Content "$p.run.txt" }
}
finally {
  if ($hostProc -and -not $hostProc.HasExited) { $hostProc.Kill(); $hostProc.WaitForExit(5000) | Out-Null }
  "head_end=$((git rev-parse HEAD).Trim())" | Add-Content "$p.run.txt"
  "end=$(Get-Date -Format o)" | Add-Content "$p.run.txt"
}
Get-Content "$p.run.txt"
Write-Output "SOAK-CURRENT-DONE"
