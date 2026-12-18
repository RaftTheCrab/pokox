$ErrorActionPreference = "Continue"
$root = "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
Write-Output "=== .env key names (values never printed) ==="
Get-Content (Join-Path $root ".env") | ForEach-Object {
  if ($_ -match "^([A-Za-z_][A-Za-z0-9_]*)=\s*(.*)$") {
    $k = $Matches[1]; $v = $Matches[2]
    if ($k -match "AIVEN|PG|HF_TOKEN|POKO") {
      $hostpart = ""
      if ($v -match "@([A-Za-z0-9.-]+):([0-9]+)/([A-Za-z0-9_]+)") { $hostpart = "host=$($Matches[1]) port=$($Matches[2]) db=$($Matches[3])" }
      Write-Output ("{0} len={1} {2}" -f $k, $v.Length, $hostpart)
    }
  }
}
Write-Output "=== repo search: kill9 / pokox_accounts / probe ==="
