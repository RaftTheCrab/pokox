# OD-8: check HF Space runtime state and recent logs without printing tokens.
$ErrorActionPreference = 'Continue'
$repo = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko'
$t = $null
Get-Content (Join-Path $repo '.env') | ForEach-Object { if ($_ -match '^HF_TOKEN=(.+)$') { $t = $Matches[1].Trim() } }
$h = @{ Authorization = "Bearer $t" }
$st = Invoke-RestMethod -Uri 'https://huggingface.co/api/spaces/raftthecrab/PokoX' -Headers $h
Write-Output ("stage: " + $st.runtime.stage)
Write-Output ("hardware: " + $st.runtime.hardware)
Write-Output ("sdk: " + $st.sdk)
Write-Output ("last commit sha: " + $st.sha)
