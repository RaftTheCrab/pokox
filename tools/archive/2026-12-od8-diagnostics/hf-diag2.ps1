$ErrorActionPreference = "Continue"
$root = "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$tok = (Get-Content (Join-Path $root ".env") | Where-Object { $_ -match '^HF_TOKEN=' }) -replace '^HF_TOKEN=',''
$h = @{ Authorization = "Bearer $tok" }

try {
  $s = Invoke-RestMethod -Uri 'https://huggingface.co/api/spaces/raftthecrab/PokoX' -Headers $h -TimeoutSec 20
  "stage=$($s.runtime.stage)"
} catch { "stage_fail: $($_.Exception.Message)" }

try {
  $r = Invoke-WebRequest -Uri 'https://raftthecrab-pokox.hf.space' -Headers $h -UseBasicParsing -TimeoutSec 20
  "http_status=$($r.StatusCode)"
} catch {
  if ($_.Exception.Response) { "http_status=$([int]$_.Exception.Response.StatusCode) (got a response - edge is up)" }
  else { "http_fail: $($_.Exception.Message)" }
}

try {
  $ws = New-Object System.Net.WebSockets.ClientWebSocket
  $cts = New-Object System.Threading.CancellationTokenSource(15000)
  $ws.ConnectAsync([Uri]'wss://raftthecrab-pokox.hf.space', $cts.Token).GetAwaiter().GetResult()
  "ws_handshake=OK state=$($ws.State)"
  $ws.Dispose()
} catch {
  $inner = $_.Exception.InnerException
  while ($inner -and $inner.InnerException) { $inner = $inner.InnerException }
  "ws_fail: $($inner.Message)"
}
