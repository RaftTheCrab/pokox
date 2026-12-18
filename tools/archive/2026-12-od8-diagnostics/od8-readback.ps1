# OD-8 repro: is the jarA session readback 500 transient or consistent?
$ErrorActionPreference = 'Continue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$base = 'https://pokox-frontend.beecon.workers.dev'
$lines = Get-Content 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\frontend\.env.local'
$key = ($lines | Where-Object { $_ -match '^NEXT_PUBLIC_FIREBASE_API_KEY=(.+)$' } | ForEach-Object { $Matches[1].Trim() } | Select-Object -First 1)
$ts = Get-Date -Format 'yyyyMMddHHmmss'

# no-cookie baseline
try {
  $r0 = Invoke-WebRequest -UseBasicParsing -Uri "$base/api/auth/session" -Headers @{ Origin = $base } -TimeoutSec 30
  Write-Output ("no-cookie GET: HTTP " + $r0.StatusCode + " " + $r0.Content)
} catch {
  $s = '?'; try { $s = [int]$_.Exception.Response.StatusCode } catch {}
  Write-Output ("no-cookie GET: HTTP " + $s + " body=" + $_.ErrorDetails.Message)
}

# fresh signup + exchange + 3 readbacks
$su = Invoke-RestMethod -Method Post -Uri "https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=$key" `
  -Body (@{ email = "od8rb$ts@pokox-test.dev"; password = "Od8-$ts-r"; returnSecureToken = $true } | ConvertTo-Json) `
  -ContentType 'application/json'
$jar = New-Object Microsoft.PowerShell.Commands.WebRequestSession
$r1 = Invoke-WebRequest -UseBasicParsing -WebSession $jar -Method Post -Uri "$base/api/auth/session" `
  -Headers @{ Origin = $base } -ContentType 'application/json' -Body (@{ idToken = $su.idToken } | ConvertTo-Json) -TimeoutSec 30
Write-Output ("POST session: HTTP " + $r1.StatusCode)

for ($i = 1; $i -le 3; $i++) {
  try {
    $r = Invoke-WebRequest -UseBasicParsing -WebSession $jar -Uri "$base/api/auth/session" -Headers @{ Origin = $base } -TimeoutSec 30
    Write-Output ("readback $i : HTTP " + $r.StatusCode + " " + $r.Content)
  } catch {
    $s = '?'; try { $s = [int]$_.Exception.Response.StatusCode } catch {}
    Write-Output ("readback $i : HTTP " + $s + " body=" + $_.ErrorDetails.Message)
  }
  Start-Sleep -Seconds 2
}
Write-Output 'RB-DONE'
