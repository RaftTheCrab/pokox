# OD-8: emit one base64 chunk of one file. Params via env: OD_FILE, OD_CHUNK (0-based), OD_CHUNK_CHARS.
$ErrorActionPreference = 'Stop'
$base = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\frontend\src\lib\server'
$f = $env:OD_FILE
$idx = [int]$env:OD_CHUNK
$size = [int]$env:OD_CHUNK_CHARS
$bytes = [IO.File]::ReadAllBytes((Join-Path $base $f))
$b64 = [Convert]::ToBase64String($bytes)
$start = $idx * $size
if ($start -ge $b64.Length) { Write-Output '===EOF==='; exit 0 }
$len = [Math]::Min($size, $b64.Length - $start)
Write-Output ("===CHUNK:" + $f + ":" + $idx + ":" + [Math]::Ceiling($b64.Length / $size) + "===")
Write-Output ($b64.Substring($start, $len))
