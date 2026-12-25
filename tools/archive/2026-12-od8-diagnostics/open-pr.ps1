# Open the PR for the host TLS fix. GITHUB_TOKEN comes from .env, never printed.
$ErrorActionPreference = "Stop"
Set-Location "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$tok = (Get-Content ".env" | Where-Object { $_ -match '^GITHUB_TOKEN=' }) -replace '^GITHUB_TOKEN=',''
if (-not $tok) { throw "GITHUB_TOKEN not found in .env" }

$body = @"
## Why

The P2 Postgres account store (PR #19) rides on TlsSocket for its mandatory TLS connection to Aiven. On Linux the host compiled the TLS stub and failed closed at startup (`host startup failed: TLS unsupported on this build`), taking the deployed HF Space down with it.

Root cause: the `POKO_WITH_OPENSSL=1` compile definition was set PUBLIC only on `poko_client_control`, which `pokox_host` does not link - so the host's TUs never saw the macro and always compiled the stub, even when the CMake option was ON.

## What changed

- Define `POKO_WITH_OPENSSL=1` globally via `add_compile_definitions` when the option is ON, so every TU compiling the TLS headers picks the real backend.
- Link `pokox_host` (and `pokox_host_test`) against `OpenSSL::SSL`/`OpenSSL::Crypto` on Linux when the option is ON, mirroring the existing WIN32 Schannel link.
- Windows/Schannel behavior is unchanged; dependency-free Linux builds (option OFF) are unchanged.

## Tradeoffs

A global `add_compile_definitions` is broader than per-target definitions; the alternative (an interface library threaded through every TLS consumer) touches more targets for the same result. The macro is inert when the option is OFF.

## Verification

- Patched on the laptop checkout; diff against `release/p0-two-client` is 15 insertions, 1 deletion in CMakeLists.txt only.
- Live verification (HF Space rebuild, WS sign-in probe, psql account-row check) runs after merge, since the Space builds from this branch.

🔗 [Obvious Project](https://app.obvious.ai/p/laptop-access-through-jarvis-vasg2E2K) · 🧵 [Obvious Thread](https://app.obvious.ai/p/laptop-access-through-jarvis-vasg2E2K?thread=th_0DSKmtpA) · 🔀 [Obvious PR Artifact](https://app.obvious.ai/prs?prRef=connect-to-jarvis-task:todo_37tqZ9pX)
"@

$payload = @{
  title = "fix(host): build the host with OpenSSL so Postgres TLS works on Linux"
  head  = "chore/hf-space-pg-connection"
  base  = "release/p0-two-client"
  body  = $body
} | ConvertTo-Json -Depth 5

$tmp = Join-Path $env:TEMP "pr-payload.json"
[System.IO.File]::WriteAllText($tmp, $payload, (New-Object System.Text.UTF8Encoding($false)))

$resp = Invoke-RestMethod -Method Post -Uri "https://api.github.com/repos/RaftTheCrab/pokox/pulls" -Headers @{ Authorization = "Bearer $tok"; Accept = "application/vnd.github+json" } -InFile $tmp -ContentType "application/json"
"pr_url=$($resp.html_url)"
"pr_number=$($resp.number)"
