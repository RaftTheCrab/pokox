# OD-8 diagnostic driver v2: boots the diag worker, grabs the /certs 500 body,
# then /verify with a real token, then prints everything.
$ErrorActionPreference = 'Continue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$frontend = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\frontend'
$outLog = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\tools\verify\od8diag-dev.log'
$errLog = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\tools\verify\od8diag-dev.err.log'
Remove-Item $outLog, $errLog -ErrorAction SilentlyContinue

$p = Start-Process -FilePath 'npx.cmd' `
  -ArgumentList 'wrangler', 'dev', '--config', 'wrangler.od8diag.jsonc', '--port', '8799' `
  -WorkingDirectory $frontend `
  -RedirectStandardOutput $outLog -RedirectStandardError $errLog `
  -WindowStyle Hidden -PassThru

$up = $false
for ($i = 0; $i -lt 25; $i++) {
  Start-Sleep -Seconds 2
  try { $null = Invoke-WebRequest -UseBasicParsing -Uri 'http://localhost:8799/certs' -TimeoutSec 5; $up = $true; break } catch { $up = $true; break }
}
Write-Output ("server responded: " + $up)

# /certs — capture status AND body either way
try {
  $certs = Invoke-WebRequest -UseBasicParsing -Uri 'http://localhost:8799/certs' -TimeoutSec 30
  Write-Output ("certs: HTTP " + $certs.StatusCode + " body=" + $certs.Content)
} catch {
  $status = '?'
  try { $status = [int]$_.Exception.Response.StatusCode } catch {}
  Write-Output ("certs: HTTP " + $status + " body=" + $_.ErrorDetails.Message)
}

# /verify with a real token
$lines = Get-Content (Join-Path $frontend '.env.local')
$key = ($lines | Where-Object { $_ -match '^NEXT_PUBLIC_FIREBASE_API_KEY=(.+)$' } | ForEach-Object { $Matches[1].Trim() } | Select-Object -First 1)
$ts = Get-Date -Format 'yyyyMMddHHmmss'
try {
  $su = Invoke-RestMethod -Method Post -Uri "https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=$key" `
    -Body (@{ email = "od8diag$ts@pokox-test.dev"; password = "Od8-$ts-d"; returnSecureToken = $true } | ConvertTo-Json) `
    -ContentType 'application/json'
  Write-Output 'signup: OK'
} catch {
  Write-Output 'signup: FAILED'; Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; exit 1
}
try {
  $v = Invoke-WebRequest -UseBasicParsing -Method Post -Uri 'http://localhost:8799/verify' `
    -Body (@{ idToken = $su.idToken } | ConvertTo-Json) -ContentType 'application/json' -TimeoutSec 30
  Write-Output ("verify: HTTP " + $v.StatusCode + " body=" + $v.Content)
} catch {
  $status = '?'
  try { $status = [int]$_.Exception.Response.StatusCode } catch {}
  Write-Output ("verify: HTTP " + $status + " body=" + $_.ErrorDetails.Message)
}

Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
Write-Output 'DIAG2-DONE'
