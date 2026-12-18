# Real-host repeated join/leave, reconnect/resync, and steady-play soak.
param(
  [string]$Build = "build-verify-509b2feb",
  [int]$UdpPort = 19777,
  [int]$WsPort = 19778,
  [int]$JoinCycles = 100,
  [int]$ReconnectCycles = 100,
  [int]$SteadySeconds = 60,
  [int]$GapMs = 50,
  [string]$Tag = "run",
  [int]$TimeoutSec = 400
)
$ErrorActionPreference = "Continue"
Set-Location (Join-Path $PSScriptRoot "..\..")
$out = "artifacts\soak-0f34ae74"
New-Item -ItemType Directory -Force -Path $out | Out-Null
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
  $null = $probe.Handle   # cache the handle so ExitCode is readable after exit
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
