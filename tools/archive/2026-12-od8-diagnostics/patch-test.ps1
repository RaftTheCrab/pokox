# OD-8: loosen the fetchMock json return type so the cert-path mock composes.
$ErrorActionPreference = 'Stop'
$p = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko\frontend\tests\unit\firebase-verify.test.ts'
$t = [IO.File]::ReadAllText($p)
$old = '  json: async () => ({ [KID]: spkiPem(publicKey) }),'
$new = '  json: async (): Promise<Record<string, string>> => ({ [KID]: spkiPem(publicKey) }),'
if (-not $t.Contains($old)) { Write-Output 'FAIL: target line not found'; exit 1 }
$t = $t.Replace($old, $new)
[IO.File]::WriteAllText($p, $t)
Write-Output 'replaced OK'
