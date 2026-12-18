# OD-8 Hyperdrive cache test: immediate readback should 500 (stale cache),
# a readback after ~65s should 200 (cache expired).
$ErrorActionPreference = 'Continue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$base = 'https://pokox-frontend.beecon.workers.dev'
$lines = Get-Content 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\frontend\.env.local'
$key = ($lines | Where-Object { $_ -match '^NEXT_PUBLIC_FIREBASE_API_KEY=(.+)$' } | ForEach-Object { $Matches[1].Trim() } | Select-Object -First 1)
$ts = Get-Date -Format 'yyyyMMddHHmmss'

$su = Invoke-RestMethod -Method Post -Uri "https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=$key" `
  -Body (@{ email = "od8hc$ts@pokox-test.dev"; password = "Od8-$ts-h"; returnSecureToken = $true } | ConvertTo-Json) `
  -ContentType 'application/json'
$jar = New-Object Microsoft.PowerShell.Commands.WebRequestSession
$r1 = Invoke-WebRequest -UseBasicParsing -WebSession $jar -Method Post -Uri "$base/api/auth/session" `
  -Headers @{ Origin = $base } -ContentType 'application/json' -Body (@{ idToken = $su.idToken } | ConvertTo-Json) -TimeoutSec 30
Write-Output ("POST session: HTTP " + $r1.StatusCode)

try {
  $r = Invoke-WebRequest -UseBasicParsing -WebSession $jar -Uri "$base/api/auth/session" -Headers @{ Origin = $base } -TimeoutSec 30
  Write-Output ("readback t+0s: HTTP " + $r.StatusCode)
} catch {
  $s = '?'; try { $s = [int]$_.Exception.Response.StatusCode } catch {}
  Write-Output ("readback t+0s: HTTP " + $s)
}

Write-Output 'sleeping 70s for cache expiry...'
Start-Sleep -Seconds 70

try {
  $r = Invoke-WebRequest -UseBasicParsing -WebSession $jar -Uri "$base/api/auth/session" -Headers @{ Origin = $base } -TimeoutSec 30
  Write-Output ("readback t+70s: HTTP " + $r.StatusCode + " " + $r.Content)
} catch {
  $s = '?'; try { $s = [int]$_.Exception.Response.StatusCode } catch {}
  Write-Output ("readback t+70s: HTTP " + $s)
}
Write-Output 'HC-DONE'
