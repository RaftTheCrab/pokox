# OD-8: raw wss SIGNIN experiment. Connects to the host, sends SIGNIN with
# the existing uid and a fresh uid, prints both replies.
$ErrorActionPreference = 'Continue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$uri = 'wss://raftthecrab-pokox.hf.space'
$ws = New-Object System.Net.WebSockets.ClientWebSocket
$cts = New-Object System.Threading.CancellationTokenSource
$ws.ConnectAsync([Uri]$uri, $cts.Token).Wait()
Write-Output ("connected: " + $ws.State)

function WsSendRecv($ws, $text) {
  $bytes = [Text.Encoding]::UTF8.GetBytes($text)
  $seg = New-Object System.ArraySegment[byte] (,$bytes)
  $ws.SendAsync($seg, [System.Net.WebSockets.WebSocketMessageType]::Text, $true, $cts.Token).Wait()
  $buf = New-Object byte[] 4096
  $sb = New-Object Text.StringBuilder
  do {
    $res = $ws.ReceiveAsync([System.ArraySegment[byte]]$buf, $cts.Token)
    $res.Wait()
    [void]$sb.Append([Text.Encoding]::UTF8.GetString($buf, 0, $res.Result.Count))
  } while (-not $res.Result.EndOfMessage)
  return $sb.ToString()
}

Write-Output ("existing: " + (WsSendRecv $ws 'SIGNIN wss-probe-fb'))
$fresh = 'wss-exp-' + (Get-Date -Format 'HHmmss')
Write-Output ("fresh ($fresh): " + (WsSendRecv $ws ("SIGNIN " + $fresh)))
Write-Output ("ping: " + (WsSendRecv $ws 'PING'))
$ws.Dispose()
Write-Output 'EXP-DONE'
