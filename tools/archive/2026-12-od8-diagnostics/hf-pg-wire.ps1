# P2 final wiring: set POKO_PG_CONNECTION on the raftthecrab/PokoX Space and
# factory-reboot it so the runtime rebuilds from the latest release branch
# (picks up the PR #19 Postgres wire-client fixes) with the secret in effect.
# Secrets (HF_TOKEN, AIVEN_3_PG_URI) are read from the repo .env and are NEVER
# printed, echoed, or written anywhere by this script.
$ErrorActionPreference = "Stop"
$root = "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$tok = $null; $pg = $null
foreach ($line in Get-Content (Join-Path $root ".env")) {
  if ($line -match "^HF_TOKEN=(.+)$") { $tok = $Matches[1].Trim() }
  if ($line -match "^AIVEN_3_PG_URI=(.+)$") { $pg = $Matches[1].Trim() }
}
if (-not $tok) { throw "HF_TOKEN not found in .env" }
if (-not $pg) { throw "AIVEN_3_PG_URI not found in .env" }
if ($pg -notmatch "pg-pokox-poko-ex\.j\.aivencloud\.com:23232") { throw "AIVEN_3_PG_URI host/port mismatch - refusing" }
$h = @{ Authorization = "Bearer $tok"; "Content-Type" = "application/json" }

# 1. Set the Space secret (write-only on the HF side)
$bodyJson = @{ key = "POKO_PG_CONNECTION"; value = $pg } | ConvertTo-Json -Compress
Invoke-RestMethod -Method Post -Uri "https://huggingface.co/api/spaces/raftthecrab/PokoX/secrets" -Headers $h -Body $bodyJson | Out-Null
Write-Output "secret_set: POKO_PG_CONNECTION (value withheld)"

# 2. Factory reboot: rebuild the Space image from the latest release branch
#    and boot with the new secret.
try {
  Invoke-WebRequest -Method Post -Uri "https://huggingface.co/api/spaces/raftthecrab/PokoX/restart?factory=true" -Headers $h -UseBasicParsing | Out-Null
  Write-Output "factory_reboot_requested"
} catch {
  Write-Output ("restart_status={0}" -f $_.Exception.Response.StatusCode.value__)
  throw
}

# 3. Report current runtime stage
Start-Sleep -Seconds 5
$s = Invoke-RestMethod -Uri "https://huggingface.co/api/spaces/raftthecrab/PokoX" -Headers $h
Write-Output ("stage={0}" -f $s.runtime.stage)
Write-Output "HF-PG-WIRE-SUBMITTED"
