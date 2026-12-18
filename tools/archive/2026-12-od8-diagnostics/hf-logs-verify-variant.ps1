# OD-8: fetch the last lines of the Space run log (bounded curl, no token echo).
$ErrorActionPreference = 'Continue'
$repo = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko'
$t = $null
Get-Content (Join-Path $repo '.env') | ForEach-Object { if ($_ -match '^HF_TOKEN=(.+)$') { $t = $Matches[1].Trim() } }
curl.exe -s --max-time 15 -H "Authorization: Bearer $t" "https://huggingface.co/api/spaces/raftthecrab/PokoX/logs/run" -o "$repo\artifacts\hf-run-log.txt"
$size = (Get-Item "$repo\artifacts\hf-run-log.txt").Length
Write-Output ("log bytes: " + $size)
if ($size -gt 0) {
  $lines = Get-Content "$repo\artifacts\hf-run-log.txt" -Tail 25
  Write-Output ($lines | Out-String)
}
