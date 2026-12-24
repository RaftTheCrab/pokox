# OD-8 v2: disable Hyperdrive query caching. Account id via GET /accounts.
$ErrorActionPreference = 'Stop'
$repo = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko'
$t = ((Get-Content (Join-Path $repo '.env') | Where-Object { $_ -match '^CLOUDFLARE_API_TOKEN=' }) -join '') -replace '^CLOUDFLARE_API_TOKEN=', ''
Write-Output ("token length: " + $t.Length)
$h = @{ Authorization = "Bearer $t"; 'Content-Type' = 'application/json' }

$acc = Invoke-RestMethod -Method Get -Uri 'https://api.cloudflare.com/client/v4/accounts' -Headers $h
if (-not $acc.success -or $acc.result.Count -eq 0) { Write-Output 'FAIL: accounts listing failed'; exit 1 }
$id = $acc.result[0].id
Write-Output ("accounts found: " + $acc.result.Count)

$uri = "https://api.cloudflare.com/client/v4/accounts/$id/hyperdrive/c1747991472543afb34ee5b19795e68c"
$r = Invoke-RestMethod -Method Patch -Uri $uri -Headers $h -Body '{"caches":{"disabled":true}}'
Write-Output ("patch success: " + $r.success)
Write-Output ("caches.disabled: " + $r.result.caches.disabled)
Write-Output ("binding id ends: ..." + $id.Substring($id.Length - 4))
