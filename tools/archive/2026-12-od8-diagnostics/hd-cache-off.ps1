# OD-8: disable Hyperdrive query caching on the portal binding (auth reads must never be stale).
$ErrorActionPreference = 'Stop'
$repo = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko'
Set-Location (Join-Path $repo 'frontend')
$t = ((Get-Content (Join-Path $repo '.env') | Where-Object { $_ -match '^CLOUDFLARE_API_TOKEN=' }) -join '') -replace '^CLOUDFLARE_API_TOKEN=', ''
$w = npx wrangler whoami 2>&1 | Out-String
$acct = [regex]::Match($w, '[a-f0-9]{32}').Value
if (-not $acct) { Write-Output 'FAIL: no account id'; exit 1 }
$h = @{ Authorization = "Bearer $t"; 'Content-Type' = 'application/json' }
$b = '{"caches":{"disabled":true}}'
$uri = "https://api.cloudflare.com/client/v4/accounts/$acct/hyperdrive/c1747991472543afb34ee5b19795e68c"
try {
  $r = Invoke-RestMethod -Method Patch -Uri $uri -Headers $h -Body $b
  Write-Output ("success: " + $r.success)
  Write-Output ("caches.disabled: " + $r.result.caches.disabled)
} catch {
  Write-Output ("PATCH failed: " + $_.Exception.Message)
  $bd = $_.ErrorDetails.Message
  if ($bd) { Write-Output $bd }
  exit 1
}
