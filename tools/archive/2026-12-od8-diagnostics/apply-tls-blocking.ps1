# Apply the TLS blocking-mode patch on a fresh branch and push it.
$ErrorActionPreference = "Stop"
Set-Location "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
# git writes progress to stderr; PS 5.1 + Stop turns that into a fake error.
# Run git through cmd so stderr stays stderr.
cmd /c "git fetch origin release/p0-two-client 2>&1" | Out-Null
if ($LASTEXITCODE -ne 0) { throw "fetch failed ($LASTEXITCODE)" }
cmd /c "git checkout -B fix/tls-blocking-handshake origin/release/p0-two-client 2>&1"
if ($LASTEXITCODE -ne 0) { throw "checkout failed ($LASTEXITCODE)" }
cmd /c "git apply --whitespace=nowarn tools/deploy/tls-blocking.patch 2>&1"
if ($LASTEXITCODE -ne 0) {
  "plain apply failed, retrying with --ignore-whitespace"
  cmd /c "git checkout -- server/net/include/poko/net/tls_openssl.hpp 2>&1"
  cmd /c "git apply --ignore-whitespace --whitespace=nowarn tools/deploy/tls-blocking.patch 2>&1"
}
if ($LASTEXITCODE -ne 0) { throw "patch apply failed ($LASTEXITCODE)" }
"applied"
cmd /c "git add server/net/include/poko/net/tls_openssl.hpp 2>&1"
cmd /c "git -c user.name=poko-deploy -c user.email=deploy@local commit -m ""fix(net): restore blocking mode before SSL_connect in the OpenSSL backend"" 2>&1"
if ($LASTEXITCODE -ne 0) { throw "commit failed ($LASTEXITCODE)" }
cmd /c "git push origin fix/tls-blocking-handshake 2>&1"
"push_exit=$LASTEXITCODE"
cmd /c "git rev-parse HEAD"
