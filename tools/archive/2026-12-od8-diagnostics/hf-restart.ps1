# OD-8: restart the HF Space runtime (soft restart, not factory rebuild).
$ErrorActionPreference = 'Continue'
$repo = 'C:\Users\mysti.LAPTOP.000\Desktop\Project Poko'
$t = $null
Get-Content (Join-Path $repo '.env') | ForEach-Object { if ($_ -match '^HF_TOKEN=(.+)$') { $t = $Matches[1].Trim() } }
$h = @{ Authorization = "Bearer $t" }
try {
  $r = Invoke-WebRequest -UseBasicParsing -Method Post -Uri 'https://huggingface.co/api/spaces/raftthecrab/PokoX/restart' -Headers $h -TimeoutSec 30
  Write-Output ("restart HTTP " + $r.StatusCode)
} catch {
  $s = '?'; try { $s = [int]$_.Exception.Response.StatusCode } catch {}
  Write-Output ("restart HTTP " + $s + " body=" + $_.ErrorDetails.Message)
}
