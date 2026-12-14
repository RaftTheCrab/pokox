param(
  [int]$ControlPort = 8787,
  [int]$UdpPort = 7777,
  [int]$WsPort = 7778,
  [string]$Secret = "dev_local_secret_change_me"
)

$ErrorActionPreference = "Stop"
$RepoRoot = Resolve-Path (Join-Path $PSScriptRoot "..\..")
Set-Location $RepoRoot

$HostExe = Join-Path $RepoRoot "build-msvc\pokox_host.exe"
if (-not (Test-Path $HostExe)) {
  throw "Missing $HostExe. Build pokox_host first."
}

$env:PORT = "$ControlPort"
$env:POKO_TICKET_SECRET = $Secret

Write-Host "Starting PokoX Control Plane on http://127.0.0.1:$ControlPort ..."
$ctrl = Start-Process -FilePath "node" -ArgumentList "backend\workers\control\src\server.ts" -PassThru -NoNewWindow

Start-Sleep -Milliseconds 600
Write-Host "Starting pokox_host on udp/$UdpPort ws/$WsPort ..."
$gameHost = Start-Process -FilePath $HostExe -ArgumentList @(
  "--port", "$UdpPort",
  "--ws-port", "$WsPort",
  "--control-host", "127.0.0.1",
  "--control-port", "$ControlPort",
  "--slot-id", "slot_local_1",
  "--secret", $Secret
) -PassThru -NoNewWindow

Write-Host "PokoX local stack running. Press Ctrl+C or Enter to stop..."
try {
  [void][System.Console]::ReadLine()
} finally {
  if ($gameHost -and -not $gameHost.HasExited) { Stop-Process -Id $gameHost.Id -Force }
  if ($ctrl -and -not $ctrl.HasExited) { Stop-Process -Id $ctrl.Id -Force }
}
