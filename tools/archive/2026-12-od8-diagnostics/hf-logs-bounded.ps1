param([string]$Scope = "runtime")
# Bounded log fetch for the PokoX Space (curl.exe --max-time, never streaming).
# Redacts any connection-string-looking token before printing.
$ErrorActionPreference = "Stop"
$root = "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$tok = $null
foreach ($line in Get-Content (Join-Path $root ".env")) {
  if ($line -match "^HF_TOKEN=(.+)$") { $tok = $Matches[1].Trim() }
}
if (-not $tok) { throw "HF_TOKEN not found in .env" }
$out = & curl.exe --max-time 30 -s -H "Authorization: Bearer $tok" "https://huggingface.co/api/spaces/raftthecrab/PokoX/logs/$Scope"
if ($null -eq $out) { Write-Output "(no log output)"; exit 0 }
$redacted = $out -replace "postgres(ql)?://\S+", "postgres://[REDACTED]"
$tail = $redacted | Select-Object -Last 60
Write-Output $tail
