# OD-8: raw wss SIGNIN experiment v2 — per-step reporting with inner exceptions.
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$uri = 'wss://raftthecrab-pokox.hf.space'
$ws = New-Object System.Net.WebSockets.ClientWebSocket
$cts = New-Object System.Threading.CancellationTokenSource

function Step($name, $scriptblock) {
  try { & $scriptblock } catch {
    $e = $_.Exception
    while ($e.InnerException) { $e = $e.InnerException }
    Write-Output ("STEP-FAIL " + $name + ": " + $e.Message)
    throw 'ABORT'
  }
}

try {
  Step 'connect' { $ws.ConnectAsync([Uri]$uri, $cts.Token).Wait(); Write-Output ("connected: " + $ws.State) }

  function WsSendRecv($text) {
    $bytes = [Text.Encoding]::UTF8.GetBytes($text)
    $seg = New-Object System.ArraySegment[byte] (,$bytes)
    $cts2 = New-Object System.Threading.CancellationTokenSource(15000)
    $ws.SendAsync($seg, [System.Net.WebSockets.WebSocketMessageType]::Text, $true, $cts2.Token).Wait()
    $buf = New-Object byte[] 65536
    $sb = New-Object Text.StringBuilder
    do {
      $res = $ws.ReceiveAsync([System.ArraySegment[byte]]$buf, $cts2.Token)
      $res.Wait()
      [void]$sb.Append([Text.Encoding]::UTF8.GetString($buf, 0, $res.Result.Count))
    } while (-not $res.Result.EndOfMessage)
    return $sb.ToString()
  }

  Step 'signin-existing' { Write-Output ("existing: " + (WsSendRecv 'SIGNIN wss-probe-fb')) }
  $fresh = 'wss-exp-' + (Get-Date -Format 'HHmmss')
  Step 'signin-fresh' { Write-Output ("fresh ($fresh): " + (WsSendRecv ("SIGNIN " + $fresh))) }
  Step 'ping' { Write-Output ("ping: " + (WsSendRecv 'PING')) }
  $ws.Dispose()
  Write-Output 'EXP-DONE'
} catch { }
