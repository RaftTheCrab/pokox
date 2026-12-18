$ErrorActionPreference = "Stop"
$root = "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$line = Get-Content (Join-Path $root ".env") | Where-Object { $_ -match "^AIVEN_3_PG_URI=" }
$val = ($line -replace "^AIVEN_3_PG_URI=","").Trim()
$sha = [System.Security.Cryptography.SHA256]::Create()
$bytes = [System.Text.Encoding]::UTF8.GetBytes($val)
$hash = ($sha.ComputeHash($bytes) | ForEach-Object { $_.ToString("x2") }) -join ""
Write-Output ("AIVEN_3_PG_URI fp={0} len={1}" -f $hash.Substring(0,16), $val.Length)
