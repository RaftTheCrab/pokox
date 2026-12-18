# OD-8: read the Hyperdrive binding's current caching configuration.
$ErrorActionPreference = 'Stop'
$repo = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko'
$t = ((Get-Content (Join-Path $repo '.env') | Where-Object { $_ -match '^CLOUDFLARE_API_TOKEN=' }) -join '') -replace '^CLOUDFLARE_API_TOKEN=', ''
$h = @{ Authorization = "Bearer $t" }
$acc = Invoke-RestMethod -Method Get -Uri 'https://api.cloudflare.com/client/v4/accounts' -Headers $h
$id = $acc.result[0].id
$r = Invoke-RestMethod -Method Get -Uri "https://api.cloudflare.com/client/v4/accounts/$id/hyperdrive/c1747991472543afb34ee5b19795e68c" -Headers $h
Write-Output ("success: " + $r.success)
$res = $r.result
Write-Output ("name: " + $res.name)
Write-Output ("id: " + $res.id)
Write-Output ("caching: " + ($res.caching | ConvertTo-Json -Compress))
Write-Output ("origin (masked): " + (($res.origin -split '@')[-1]))
Write-Output ("origin port: " + $res.origin_port)
Write-Output ("origin scheme: " + $res.origin_scheme)
