# Verification harness: real pokox_host + two independent pokox_ws_client processes.
# Read-only with respect to source; writes only under artifacts/demo-509b2feb/.
param(
  [string]$Build = "build-verify-509b2feb",
  [int]$UdpPort = 17777,
  [int]$WsPort = 17778,
  [int]$Seconds = 8
)
$ErrorActionPreference = "Continue"
Set-Location (Join-Path $PSScriptRoot "..\..")
$out = "artifacts\demo-509b2feb"
New-Item -ItemType Directory -Force -Path $out | Out-Null
$head = (git rev-parse HEAD).Trim()
"head=$head start=$(Get-Date -Format o)" | Set-Content "$out\run.txt"

$host_p = Start-Process -FilePath "$Build\pokox_host.exe" -ArgumentList "--port $UdpPort --ws-port $WsPort --tick-hz 30 --secret verify-dev-secret" -NoNewWindow -PassThru -RedirectStandardOutput "$out\host.out" -RedirectStandardError "$out\host.err"
Start-Sleep -Seconds 2
"host_alive_after_2s=$(-not $host_p.HasExited)" | Add-Content "$out\run.txt"

$a = Start-Process -FilePath "$Build\pokox_ws_client.exe" -ArgumentList "--host 127.0.0.1 --port $WsPort --uid verify-a --seconds $Seconds" -NoNewWindow -PassThru -RedirectStandardOutput "$out\client_a.out" -RedirectStandardError "$out\client_a.err"
Start-Sleep -Milliseconds 700
$b = Start-Process -FilePath "$Build\pokox_ws_client.exe" -ArgumentList "--host 127.0.0.1 --port $WsPort --uid verify-b --seconds $Seconds" -NoNewWindow -PassThru -RedirectStandardOutput "$out\client_b.out" -RedirectStandardError "$out\client_b.err"

$null = $a.WaitForExit(($Seconds + 15) * 1000)
$null = $b.WaitForExit(($Seconds + 15) * 1000)
if (-not $a.HasExited) { $a.Kill(); "client_a=KILLED_TIMEOUT" | Add-Content "$out\run.txt" }
if (-not $b.HasExited) { $b.Kill(); "client_b=KILLED_TIMEOUT" | Add-Content "$out\run.txt" }
"client_a_exit=$($a.ExitCode) client_b_exit=$($b.ExitCode)" | Add-Content "$out\run.txt"
"host_alive_after_clients=$(-not $host_p.HasExited)" | Add-Content "$out\run.txt"
Start-Sleep -Seconds 1
if (-not $host_p.HasExited) { $host_p.Kill() }
"end=$(Get-Date -Format o)" | Add-Content "$out\run.txt"
Get-Content "$out\run.txt"
