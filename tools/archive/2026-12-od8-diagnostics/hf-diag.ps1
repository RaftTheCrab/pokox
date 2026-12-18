$ErrorActionPreference = "Continue"
$root = "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$tok = (Get-Content (Join-Path $root ".env") | Where-Object { $_ -match '^HF_TOKEN=' }) -replace '^HF_TOKEN=',''
$h = @{ Authorization = "Bearer $tok" }

# 1. Space stage
try {
  $s = Invoke-RestMethod -Uri 'https://huggingface.co/api/spaces/raftthecrab/PokoX' -Headers $h -TimeoutSec 20
  "stage=$($s.runtime.stage)"
} catch { "stage_fail: $($_.Exception.Message)" }

# 2. Plain HTTPS probe of the app URL
try {
  $r = Invoke-WebRequest -Uri 'https://raftthecrab-pokox.hf.space' -Headers $h -UseBasicParsing -TimeoutSec 20
  "http_status=$($r.StatusCode)"
} catch {
  if ($_.Exception.Response) { "http_status=$([int]$_.Exception.Response.StatusCode) (with response - server is up)" }
  else { "http_fail: $($_.Exception.Message)" }
}

# 3. WebSocket handshake attempt with detailed error
try {
  $ws = New-Object System.Net.WebSockets.ClientWebSocket
  $cts = New-Object System.Threading.CancellationTokenSource(15000)
  $ws.ConnectAsync([Uri]'wss://raftthecrab-pokox.hf.space', $cts.Token).GetAwaiter().GetResult()
  "ws_handshake=OK state=$($ws.State)"
  $ws.Dispose()
} catch {
  $inner = $_.Exception.InnerException
  while ($inner.InnerException) { $inner = $inner.InnerException }
  "ws_fail: $($inner.Message)"
}

# 4. Runtime logs (last lines)
try {
  $resp = Invoke-WebRequest -Uri 'https://huggingface.co/api/spaces/raftthecrab/PokoX/logs/run' -Headers $h -UseBasicParsing -TimeoutSec 20
  "==== run log tail ===="
  ($resp.Content -split "`n" | Select-Object -Last 15) -join "`n"
} catch { "log_fail: $($_.Exception.Message)" }
