# OD-8: apply base64 files from tools/verify/b64-in to the server sources.
$ErrorActionPreference = 'Stop'
$base = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\frontend\src\lib\server'
$inDir = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\tools\verify\b64-in'
foreach ($f in @('pg.ts', 'store.ts', 'account-link.ts', 'chat-store.ts')) {
  $b64 = [IO.File]::ReadAllText((Join-Path $inDir ($f + '.b64'))).Trim()
  $bytes = [Convert]::FromBase64String($b64)
  [IO.File]::WriteAllBytes((Join-Path $base $f), $bytes)
  Write-Output ($f + ' <- ' + $bytes.Length + ' bytes')
}
