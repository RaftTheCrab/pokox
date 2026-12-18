$ErrorActionPreference = "Continue"
$root = "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
try {
  $ws = New-Object System.Net.WebSockets.ClientWebSocket
  $cts = New-Object System.Threading.CancellationTokenSource(15000)
  $ws.ConnectAsync([Uri]'wss://raftthecrab-pokox.hf.space', $cts.Token).GetAwaiter().GetResult()
  "anon_ws_handshake=OK state=$($ws.State)"
  $ws.Dispose()
} catch {
  $inner = $_.Exception.InnerException
  while ($inner -and $inner.InnerException) { $inner = $inner.InnerException }
  "anon_ws_fail: $($inner.Message)"
}
