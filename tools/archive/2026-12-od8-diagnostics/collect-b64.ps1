# OD-8: write base64 of the four server files to disk for reliable transfer.
$ErrorActionPreference = 'Stop'
$base = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\frontend\src\lib\server'
$outDir = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\tools\verify\b64'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
foreach ($f in @('pg.ts', 'store.ts', 'account-link.ts', 'chat-store.ts')) {
  $bytes = [IO.File]::ReadAllBytes((Join-Path $base $f))
  $b64 = [Convert]::ToBase64String($bytes)
  [IO.File]::WriteAllText((Join-Path $outDir ($f + '.b64')), $b64)
  Write-Output ($f + ' -> ' + $b64.Length + ' b64 chars')
}
