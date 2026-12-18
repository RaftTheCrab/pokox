# OD-8 staging proof: persistent chat history across two independent sessions.
# Reads the Firebase web API key from the gitignored frontend/.env.local (value
# never printed). Flow: REST signUp -> verified-token session exchange in cookie
# jar A -> POST a chat message -> fresh jar B reads the public history and must
# contain the marker. Prints statuses and pass/fail only; no secrets.
$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$base = 'https://pokox-frontend.beecon.workers.dev'
$envLocal = 'C:/Users/mysti.LAPTOP.000/Desktop/Project Poko/frontend/.env.local'
$key = $null
Get-Content $envLocal | ForEach-Object {
  if ($_ -match '^NEXT_PUBLIC_FIREBASE_API_KEY=(.+)$') { $key = $Matches[1].Trim() }
}
if (-not $key) { Write-Output 'FAIL: no NEXT_PUBLIC_FIREBASE_API_KEY in frontend/.env.local'; exit 1 }

$ts = Get-Date -Format 'yyyyMMddHHmmss'
$email = "od8proof$ts@pokox-test.dev"
$pass = "Od8-" + $ts + "-proof"
$marker = "od8-proof-$ts jar A message"
$origin = @{ Origin = $base }

# 1. Firebase REST signUp (email/password provider must be enabled)
try {
  $su = Invoke-RestMethod -Method Post -Uri "https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=$key" `
    -Body (@{ email = $email; password = $pass; returnSecureToken = $true } | ConvertTo-Json) `
    -ContentType 'application/json'
  Write-Output 'signup: OK'
} catch {
  $code = $null
  try { $code = ($_.ErrorDetails.Message | ConvertFrom-Json).error.message } catch {}
  Write-Output "signup: FAILED ($code)"
  exit 1
}

# 2. Jar A: exchange the verified ID token for a portal session
$jarA = New-Object Microsoft.PowerShell.Commands.WebRequestSession
try {
  $r1 = Invoke-WebRequest -UseBasicParsing -WebSession $jarA -Method Post -Uri "$base/api/auth/session" `
    -Headers $origin -ContentType 'application/json' `
    -Body (@{ idToken = $su.idToken } | ConvertTo-Json)
  Write-Output ("jarA session: HTTP " + $r1.StatusCode + " body=" + $r1.Content)
} catch {
  Write-Output ("jarA session: FAILED " + $_.Exception.Message)
  exit 1
}

# 3. Jar A: session readback (wallet/avatar must resolve for the linked account)
try {
  $r2 = Invoke-WebRequest -UseBasicParsing -WebSession $jarA -Uri "$base/api/auth/session" -Headers $origin
  Write-Output ("jarA readback: HTTP " + $r2.StatusCode + " auth=" + (($r2.Content | ConvertFrom-Json).authenticated))
} catch { Write-Output ("jarA readback: FAILED " + $_.Exception.Message) }

# 4. Jar A: persist a chat message in the bakery lobby
try {
  $r3 = Invoke-WebRequest -UseBasicParsing -WebSession $jarA -Method Post -Uri "$base/api/games/bakery/chat" `
    -Headers $origin -ContentType 'application/json' `
    -Body (@{ uid = 'staging-probe'; text = $marker } | ConvertTo-Json)
  Write-Output ("jarA chat POST: HTTP " + $r3.StatusCode + " body=" + $r3.Content)
} catch {
  Write-Output ("jarA chat POST: FAILED " + $_.Exception.Message)
  exit 1
}

# 5. Jar B (fresh, unauthenticated): read the public history
$jarB = New-Object Microsoft.PowerShell.Commands.WebRequestSession
try {
  $r4 = Invoke-WebRequest -UseBasicParsing -WebSession $jarB -Uri "$base/api/games/bakery/chat" -Headers $origin
  $rows = ($r4.Content | ConvertFrom-Json).messages
  $found = $false
  foreach ($m in $rows) { if ($m.body -eq $marker) { $found = $true; Write-Output ("jarB found row: author=" + $m.authorUsername + " at=" + $m.createdAt) } }
  Write-Output ("jarB history count: " + $rows.Count)
  if ($found) { Write-Output 'PROOF: PASS - cross-session chat history verified' } else { Write-Output 'PROOF: FAIL - marker not in history' }
} catch { Write-Output ("jarB GET: FAILED " + $_.Exception.Message); exit 1 }
