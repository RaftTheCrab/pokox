# OD-8: emit base64 of the four server files for precise local editing.
$ErrorActionPreference = 'Stop'
$base = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\frontend\src\lib\server'
foreach ($f in @('pg.ts', 'store.ts', 'account-link.ts', 'chat-store.ts')) {
  $bytes = [IO.File]::ReadAllBytes((Join-Path $base $f))
  $b64 = [Convert]::ToBase64String($bytes)
  Write-Output "===FILE:$f==="
  Write-Output $b64
}
