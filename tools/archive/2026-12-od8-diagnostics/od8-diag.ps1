# OD-8 diagnostic: capture response bodies for the session exchange.
$ErrorActionPreference = 'Continue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$base = 'https://pokox-frontend.beecon.workers.dev'
$envLocal = 'C:/Users/mysti.LAPTOP.000/Desktop/Project Poko/frontend/.env.local'
$key = $null
Get-Content $envLocal | ForEach-Object { if ($_ -match '^NEXT_PUBLIC_FIREBASE_API_KEY=(.+)$') { $key = $Matches[1].Trim() } }
$ts = Get-Date -Format 'yyyyMMddHHmmss'
$email = "od8diag$ts@pokox-test.dev"
$pass = "Od8-" + $ts + "-d"
$su = Invoke-RestMethod -Method Post -Uri "https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=$key" -Body (@{ email = $email; password = $pass; returnSecureToken = $true } | ConvertTo-Json) -ContentType 'application/json'
Write-Output 'signup: OK'

function PostSession($bodyJson, $label) {
  try {
    $r = Invoke-WebRequest -UseBasicParsing -Method Post -Uri "$base/api/auth/session" -Headers @{ Origin = $base } -ContentType 'application/json' -Body $bodyJson
    Write-Output ($label + ': HTTP ' + $r.StatusCode + ' ' + $r.Content)
  } catch {
    $resp = $_.Exception.Response
    $status = if ($resp) { [int]$resp.StatusCode } else { '?' }
    $bodyText = $_.ErrorDetails.Message
    Write-Output ($label + ': HTTP ' + $status + ' body=' + $bodyText)
  }
}

PostSession '{}' 'empty-body'
PostSession '{"idToken":"garbage"}' 'garbage-token'
PostSession '{"idToken":"a.b.c"}' 'three-segments'

# Tampered signature: real header+payload, flipped signature first char
$parts = $su.idToken.Split('.')
$flip = if ($parts[2][0] -eq 'A') { 'B' } else { 'A' }
$tampered = $parts[0] + '.' + $parts[1] + '.' + $flip + $parts[2].Substring(1)
PostSession ('{"idToken":"' + $tampered + '"}') 'tampered-signature'
Write-Output 'DIAG-DONE'
