# Runs the wss SIGNIN experiment and prints output (bridge-friendly wrapper).
try {
  $out = & 'C:/Users/mysti.LAPTOP.000/Desktop/Project Poko/tools/verify/wss-exp.ps1' 2>&1 | Out-String
  Write-Output $out
} catch {
  Write-Output ("WRAP-ERR: " + $_.Exception.Message)
}
