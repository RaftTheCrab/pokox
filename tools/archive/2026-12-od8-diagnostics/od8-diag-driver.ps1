# OD-8 diagnostic driver: boots the temp diag worker in local workerd,
# then probes /certs and /verify with a real Firebase token. One script,
# no nested shell quoting. Prints stage-by-stage results.
$ErrorActionPreference = 'Continue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$frontend = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\frontend'
$outLog = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\tools\verify\od8diag-dev.log'
$errLog = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\tools\verify\od8diag-dev.err.log'
Remove-Item $outLog, $errLog -ErrorAction SilentlyContinue

Write-Output 'stage: starting wrangler dev'
$p = Start-Process -FilePath 'npx.cmd' `
  -ArgumentList 'wrangler', 'dev', '--config', 'wrangler.od8diag.jsonc', '--port', '8799' `
  -WorkingDirectory $frontend `
  -RedirectStandardOutput $outLog -RedirectStandardError $errLog `
  -WindowStyle Hidden -PassThru
Write-Output ("started pid " + $p.Id)

# Poll for readiness
$ready = $false
for ($i = 0; $i -lt 30; $i++) {
  Start-Sleep -Seconds 2
  try {
    $null = Invoke-WebRequest -UseBasicParsing -Uri 'http://localhost:8799/certs' -TimeoutSec 5
    $ready = $true
    break
  } catch {
    $r = $_.Exception.Response
    if ($r -and [int]$r.StatusCode -eq 404) { $ready = $true; break }  # server up, wrong path
  }
}
Write-Output ("stage: ready=" + $ready)
if (-not $ready) {
  Write-Output '--- stdout log ---'
  Get-Content $outLog -ErrorAction SilentlyContinue | Select-Object -First 30
  Write-Output '--- stderr log ---'
  Get-Content $errLog -ErrorAction SilentlyContinue | Select-Object -First 30
  Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
  exit 1
}

# 1. /certs — does workerd reach Google and how many kids?
try {
  $certs = Invoke-RestMethod -Uri 'http://localhost:8799/certs' -TimeoutSec 30
  Write-Output ("certs: status=" + $certs.status + " kids=" + $certs.kids)
} catch {
  Write-Output ("certs: FAILED " + $_.Exception.Message)
  $c = $_.ErrorDetails.Message; if ($c) { Write-Output ("certs body: " + $c) }
}

# 2. /verify with a real token
$lines = Get-Content (Join-Path $frontend '.env.local')
$key = ($lines | Where-Object { $_ -match '^NEXT_PUBLIC_FIREBASE_API_KEY=(.+)$' } | ForEach-Object { $Matches[1].Trim() } | Select-Object -First 1)
$ts = Get-Date -Format 'yyyyMMddHHmmss'
try {
  $su = Invoke-RestMethod -Method Post -Uri "https://identitytoolkit.googleapis.com/v1/accounts:signUp?key=$key" `
    -Body (@{ email = "od8diag$ts@pokox-test.dev"; password = "Od8-$ts-d"; returnSecureToken = $true } | ConvertTo-Json) `
    -ContentType 'application/json'
  Write-Output 'signup: OK'
} catch {
  Write-Output 'signup: FAILED'
  Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
  exit 1
}
try {
  $v = Invoke-RestMethod -Method Post -Uri 'http://localhost:8799/verify' `
    -Body (@{ idToken = $su.idToken } | ConvertTo-Json) -ContentType 'application/json' -TimeoutSec 30
  Write-Output ("verify: ok=" + $v.ok + " sub=" + $v.sub + " aud=" + $v.aud)
} catch {
  Write-Output ("verify: FAILED " + $_.Exception.Message)
  $b = $_.ErrorDetails.Message; if ($b) { Write-Output ("verify body: " + $b) }
}

Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
Write-Output 'DIAG-DRIVER-DONE'
