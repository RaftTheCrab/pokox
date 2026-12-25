# Open the PR for the TLS blocking-handshake fix. GITHUB_TOKEN comes from .env, never printed.
$ErrorActionPreference = "Stop"
Set-Location "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$tok = (Get-Content ".env" | Where-Object { $_ -match '^GITHUB_TOKEN=' }) -replace '^GITHUB_TOKEN=',''
if (-not $tok) { throw "GITHUB_TOKEN not found in .env" }

$body = @"
## Why

After PR #20 the host finally compiles the OpenSSL backend, but the TLS handshake with Aiven still fails at startup with an empty error queue (`error:00000000`), so the Space cannot open its mandatory TLS connection to Postgres. Reproduced locally against the live Aiven instance.

Root cause: `tcp_connect` hands over a non-blocking socket (its connect loop needs that), but `TlsSocket::connect_on`/`connect` never restore blocking mode before `SSL_connect`. On a non-blocking fd the first `SSL_connect` returns `SSL_ERROR_WANT_READ`, which the code treats as a hard failure while the OpenSSL error queue is empty - hence `error:00000000`. The Windows Schannel path drives the socket differently and never hit this.

## What changed

- Restore blocking mode on the socket before `SSL_connect` in both `connect_on` and `connect` of the OpenSSL backend (2 call sites, 6 lines).

## Tradeoffs

Blocking `SSL_connect` is correct here: the PG client is synchronous and bounded by its own connect timeout. A non-blocking drive loop would be a larger redesign for no current consumer.

## Verification

- Reproduced the exact failure locally against Aiven before the fix (`host startup failed: tls: handshake ... (error:00000000...)`).
- After the fix, the same binary starts cleanly against the same instance and logs `pokox host: account store: postgres`.
- Space rebuild + live WS probe + psql account-row check follow the merge.

🔗 [Obvious Project](https://app.obvious.ai/p/laptop-access-through-jarvis-vasg2E2K) · 🧵 [Obvious Thread](https://app.obvious.ai/p/laptop-access-through-jarvis-vasg2E2K?thread=th_0DSKmtpA) · 🔀 [Obvious PR Artifact](https://app.obvious.ai/prs?prRef=connect-to-jarvis-task:todo_37tqZ9pX)
"@

$payload = @{
  title = "fix(net): restore blocking mode before SSL_connect in the OpenSSL backend"
  head  = "fix/tls-blocking-handshake"
  base  = "release/p0-two-client"
  body  = $body
} | ConvertTo-Json -Depth 5

$tmp = Join-Path $env:TEMP "pr-payload2.json"
[System.IO.File]::WriteAllText($tmp, $payload, (New-Object System.Text.UTF8Encoding($false)))

$resp = Invoke-RestMethod -Method Post -Uri "https://api.github.com/repos/RaftTheCrab/pokox/pulls" -Headers @{ Authorization = "Bearer $tok"; Accept = "application/vnd.github+json" } -InFile $tmp -ContentType "application/json"
"pr_url=$($resp.html_url)"
"pr_number=$($resp.number)"
