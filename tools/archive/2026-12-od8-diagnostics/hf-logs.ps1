$ErrorActionPreference = "Continue"
$root = "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$tok = (Get-Content (Join-Path $root ".env") | Where-Object { $_ -match '^HF_TOKEN=' }) -replace '^HF_TOKEN=',''
"==== run log (first 15s of stream) ===="
curl.exe -s --max-time 15 -H "Authorization: Bearer $tok" "https://huggingface.co/api/spaces/raftthecrab/PokoX/logs/run"
""
"==== build log tail (first 15s of stream) ===="
curl.exe -s --max-time 15 -H "Authorization: Bearer $tok" "https://huggingface.co/api/spaces/raftthecrab/PokoX/logs/build" | Select-Object -Last 30
