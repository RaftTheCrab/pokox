$ErrorActionPreference = "Continue"
$root = "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$tok = (Get-Content (Join-Path $root ".env") | Where-Object { $_ -match '^HF_TOKEN=' }) -replace '^HF_TOKEN=',''
try {
  $ws = New-Object System.Net.WebSockets.ClientWebSocket
  $ws.Options.SetRequestHeader("Authorization", "Bearer $tok")
  $cts = New-Object System.Threading.CancellationTokenSource(15000)
  $ws.ConnectAsync([Uri]'wss://raftthecrab-pokox.hf.space', $cts.Token).GetAwaiter().GetResult()
  "ws_auth_handshake=OK state=$($ws.State)"
  $ws.Dispose()
} catch {
  $inner = $_.Exception.InnerException
  while ($inner -and $inner.InnerException) { $inner = $inner.InnerException }
  "ws_auth_fail: $($inner.Message)"
}
