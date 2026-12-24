# Deploy pokox_host to a NEW Hugging Face Docker Space (raftthecrab/PokoX-demo).
# The existing raftthecrab/PokoX space (Chords AI Trainer) is NOT touched.
$ErrorActionPreference = "Stop"
$tok = (Get-Content ".env" | Where-Object { $_ -match '^HF_TOKEN=' }) -replace '^HF_TOKEN=',''
$h = @{ Authorization = "Bearer $tok"; "Content-Type" = "application/json" }

# 1. Create the Space (idempotent)
$body = '{"type":"space","name":"PokoX-demo","sdk":"docker","private":true}'
try { Invoke-RestMethod -Method Post -Uri 'https://huggingface.co/api/repos/create' -Headers $h -Body $body | Out-Null; "space_created" } catch { if ($_.Exception.Message -match 'already|409|exists') { "space_exists_ok" } else { throw } }

# 2. Set the ticket secret on the Space (write-only on HF side)
$sb = '{"key":"POKO_TICKET_SECRET","value":"poko-demo-' + [guid]::NewGuid().ToString('N').Substring(0,24) + '"}'
Invoke-RestMethod -Method Post -Uri 'https://huggingface.co/api/spaces/raftthecrab/PokoX-demo/secrets' -Headers $h -Body $sb | Out-Null
"secret_set"

# 3. Clone, write deploy files, push
$tmp = Join-Path $env:TEMP "pokox-hf-space"
if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
$enc = [uri]::EscapeDataString($tok)
git clone "https://raftthecrab:$enc@huggingface.co/spaces/raftthecrab/PokoX-demo" $tmp 2>&1 | ForEach-Object { if ($_ -notmatch $tok) { $_ } }
Set-Location $tmp

@'
---
title: PokoX Demo Host
emoji: game
colorFrom: indigo
colorTo: purple
sdk: docker
app_port: 7860
pinned: false
---

# PokoX demo host

Runs the P0 two-client multiplayer host (release/p0-two-client) as a public WebSocket endpoint.
Clients connect to wss://raftthecrab-pokox-demo.hf.space (TLS terminates at the HF edge).
'@ | Set-Content README.md

@'
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends cmake ninja-build git g++ ca-certificates && rm -rf /var/lib/apt/lists/*
WORKDIR /src
RUN git clone --depth 1 --branch release/p0-two-client https://github.com/RaftTheCrab/pokox.git .
RUN cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF && cmake --build build --target pokox_host --parallel 2
EXPOSE 7860
CMD ["sh", "-c", "exec build/pokox_host --ws-port 7860 --tick-hz 30 --secret $POKO_TICKET_SECRET"]
'@ | Set-Content Dockerfile

git add README.md Dockerfile
git -c user.name="poko-deploy" -c user.email="deploy@local" commit -m "Deploy pokox_host from release/p0-two-client"
git push origin main 2>&1 | ForEach-Object { if ($_ -notmatch $tok) { $_ } }
"pushed"

# 4. Report build status
Start-Sleep -Seconds 5
$s = Invoke-RestMethod -Uri 'https://huggingface.co/api/spaces/raftthecrab/PokoX-demo' -Headers $h
"stage=$($s.runtime.stage)"
"HF-DEPLOY-SUBMITTED"
