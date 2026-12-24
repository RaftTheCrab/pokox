# Verification harness: real pokox_host + live_session_probe (reconnect, stale nonce, malformed frame).
# Writes only under artifacts/live-509b2feb/. Always stops the host it started.
param(
  [string]$Build = "build-verify-509b2feb",
  [int]$UdpPort = 18777,
  [int]$WsPort = 18778,
  [int]$ProbeTimeoutSec = 90
)
$ErrorActionPreference = "Continue"
Set-Location (Join-Path $PSScriptRoot "..\..")
$out = "artifacts\live-509b2feb"
New-Item -ItemType Directory -Force -Path $out | Out-Null
Remove-Item "$out\probe.out","$out\probe.err","$out\host.out","$out\host.err" -ErrorAction SilentlyContinue
$head0 = (git rev-parse HEAD).Trim()
"head_start=$head0" | Set-Content "$out\run.txt"
"start=$(Get-Date -Format o)" | Add-Content "$out\run.txt"

$hostProc = $null
$probeExit = 999
try {
  $hostProc = Start-Process -FilePath "$Build\pokox_host.exe" -ArgumentList "--port $UdpPort --ws-port $WsPort --tick-hz 30 --secret verify-dev-secret" -WindowStyle Hidden -PassThru -RedirectStandardOutput "$out\host.out" -RedirectStandardError "$out\host.err"
  Start-Sleep -Seconds 2
  "host_pid=$($hostProc.Id) host_alive_before_probe=$(-not $hostProc.HasExited)" | Add-Content "$out\run.txt"

  $probe = Start-Process -FilePath "$out\live_session_probe.exe" -ArgumentList "$WsPort" -WindowStyle Hidden -PassThru -RedirectStandardOutput "$out\probe.out" -RedirectStandardError "$out\probe.err"
  if ($probe.WaitForExit($ProbeTimeoutSec * 1000)) {
    $probe.WaitForExit()
    $probeExit = $probe.ExitCode
    "probe_exit=$probeExit" | Add-Content "$out\run.txt"
  } else {
    $probe.Kill()
    "probe_exit=KILLED_TIMEOUT_${ProbeTimeoutSec}s" | Add-Content "$out\run.txt"
  }
  $hostProc.Refresh()
  "host_alive_after_probe=$(-not $hostProc.HasExited)" | Add-Content "$out\run.txt"
  if ($hostProc.HasExited) { "host_exit=$($hostProc.ExitCode)" | Add-Content "$out\run.txt" }
}
finally {
  if ($hostProc -and -not $hostProc.HasExited) { $hostProc.Kill(); $hostProc.WaitForExit(5000) | Out-Null }
  $head1 = (git rev-parse HEAD).Trim()
  "head_end=$head1" | Add-Content "$out\run.txt"
  "end=$(Get-Date -Format o)" | Add-Content "$out\run.txt"
}
exit $probeExit
