# Recycle the existing raftthecrab/PokoX Space as the PokoX demo host.
# Dockerfile includes libssl-dev and -DPOKO_WITH_OPENSSL=ON: the Postgres wire
# client needs OpenSSL on Linux (PR #20 defines the macro, the image must link
# the library and turn the option on). Changing the apt layer also busts the
# HF build cache so the git-clone layer re-runs against fresh branch head.
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot)
$tok = (Get-Content (Join-Path $root ".env") | Where-Object { $_ -match '^HF_TOKEN=' }) -replace '^HF_TOKEN=',''
if (-not $tok) { throw "HF_TOKEN not found in $root\.env" }
$h = @{ Authorization = "Bearer $tok"; "Content-Type" = "application/json" }

# 1. Fresh ticket secret on the Space (write-only on HF side)
$sb = '{"key":"POKO_TICKET_SECRET","value":"poko-demo-' + [guid]::NewGuid().ToString('N').Substring(0,24) + '"}'
Invoke-RestMethod -Method Post -Uri 'https://huggingface.co/api/spaces/raftthecrab/PokoX/secrets' -Headers $h -Body $sb | Out-Null
"secret_set"

# 2. Clone, wipe old content, write deploy files, push
$tmp = Join-Path $env:TEMP "pokox-hf-recycle"
if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
$enc = [uri]::EscapeDataString($tok)
$ErrorActionPreference = "Continue"
git clone "https://raftthecrab:$enc@huggingface.co/spaces/raftthecrab/PokoX" $tmp 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -notmatch $tok } | Out-Null
if ($LASTEXITCODE -ne 0) { throw "clone failed ($LASTEXITCODE)" }
Set-Location $tmp
git rm -rfq . 2>$null
# Keep the existing Space README: HF YAML metadata (incl. the emoji) must not
# be regenerated here — a mangled emoji fails the push hook.
git checkout HEAD -- README.md

@'
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends cmake ninja-build git g++ ca-certificates libssl-dev && rm -rf /var/lib/apt/lists/*
WORKDIR /src
RUN git clone --depth 1 --branch release/p0-two-client https://github.com/RaftTheCrab/pokox.git .
RUN cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DPOKO_WITH_OPENSSL=ON && cmake --build build --target pokox_host --parallel 2
EXPOSE 7860
CMD ["sh", "-c", "exec stdbuf -oL build/pokox_host --ws-port 7860 --tick-hz 30 --secret $POKO_TICKET_SECRET"]
'@ | Set-Content Dockerfile

# 1b. Keep the Postgres connection secret current from the canonical value
# stored in .env (AIVEN_3_PG_URI == canonical Aiven instance, fingerprint-verified).
$pg = (Get-Content (Join-Path $root ".env") | Where-Object { $_ -match '^AIVEN_3_PG_URI=' }) -replace '^AIVEN_3_PG_URI=',''
if ($pg) {
  $sb2 = '{"key":"POKO_PG_CONNECTION","value":' + ($pg | ConvertTo-Json) + '}'
  Invoke-RestMethod -Method Post -Uri 'https://huggingface.co/api/spaces/raftthecrab/PokoX/secrets' -Headers $h -Body $sb2 | Out-Null
  "pg_secret_set"
}

git add Dockerfile
git -c user.name="poko-deploy" -c user.email="deploy@local" commit -m "Recycle Space: build the demo host with OpenSSL (release/p0-two-client)"
if ($LASTEXITCODE -ne 0) { throw "commit failed ($LASTEXITCODE)" }
git push origin main 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -notmatch $tok }
if ($LASTEXITCODE -ne 0) { throw "push failed ($LASTEXITCODE)" }
$ErrorActionPreference = "Stop"
"pushed"

# 3. Report build status
Start-Sleep -Seconds 5
$s = Invoke-RestMethod -Uri 'https://huggingface.co/api/spaces/raftthecrab/PokoX' -Headers $h
"stage=$($s.runtime.stage)"
"HF-RECYCLE-SUBMITTED"
