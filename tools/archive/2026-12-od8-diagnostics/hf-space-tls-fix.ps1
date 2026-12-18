# Fix the raftthecrab/PokoX Space image for the P2 Postgres store: build with
# OpenSSL (POKO_WITH_OPENSSL=ON) so the PR #19 Postgres wire client can do
# TLS to Aiven. Pushing the Dockerfile change triggers the Space rebuild.
# HF_TOKEN is read from .env and never printed.
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot)
$tok = (Get-Content (Join-Path $root ".env") | Where-Object { $_ -match '^HF_TOKEN=' }) -replace '^HF_TOKEN=',''
if (-not $tok) { throw "HF_TOKEN not found in .env" }
$tmp = Join-Path $env:TEMP "pokox-hf-tlsfix"
if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
$enc = [uri]::EscapeDataString($tok)
$ErrorActionPreference = "Continue"
git clone "https://raftthecrab:$enc@huggingface.co/spaces/raftthecrab/PokoX" $tmp 2>&1 | Where-Object { "$_" -notmatch $tok } | Out-Null
if ($LASTEXITCODE -ne 0) { throw "clone failed ($LASTEXITCODE)" }
Set-Location $tmp

$dockerfile = @'

FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends cmake ninja-build git g++ ca-certificates libssl-dev && rm -rf /var/lib/apt/lists/*
WORKDIR /src
RUN git clone --depth 1 --branch release/p0-two-client https://github.com/RaftTheCrab/pokox.git .
RUN cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DPOKO_WITH_OPENSSL=ON && cmake --build build --target pokox_host --parallel 2
EXPOSE 7860
CMD ["sh", "-c", "exec build/pokox_host --ws-port 7860 --tick-hz 30 --secret $POKO_TICKET_SECRET"]
'@
Set-Content Dockerfile $dockerfile

git add Dockerfile
git -c user.name="poko-deploy" -c user.email="deploy@local" commit -m "Build with POKO_WITH_OPENSSL: P2 Postgres store needs TLS to Aiven"
if ($LASTEXITCODE -ne 0) { throw "commit failed ($LASTEXITCODE)" }
git push origin main 2>&1 | ForEach-Object { "$_" } | Where-Object { $_ -notmatch $tok }
if ($LASTEXITCODE -ne 0) { throw "push failed ($LASTEXITCODE)" }
$ErrorActionPreference = "Stop"
"pushed"

Start-Sleep -Seconds 5
$h = @{ Authorization = "Bearer $tok" }
$s = Invoke-RestMethod -Uri "https://huggingface.co/api/spaces/raftthecrab/PokoX" -Headers $h
"stage=$($s.runtime.stage)"
"HF-TLS-FIX-SUBMITTED"
