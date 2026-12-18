# P2 fix: pokox_host compiles the TLS stub on Linux because the
# POKO_WITH_OPENSSL=1 macro is only defined PUBLIC on poko_client_control,
# which the host does not link. Define the macro globally when the option is
# on, and give the host (and its test) the OpenSSL link on Linux.
$ErrorActionPreference = "Stop"
Set-Location "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"

$path = "CMakeLists.txt"
$text = Get-Content $path -Raw
# Normalize CRLF to LF for exact matching; written back with CRLF below.
$text = $text.Replace("`r`n", "`n")

$old1 = @'
if(WIN32)
  # P1 TLS: the Schannel backend of tls_socket.hpp is inline in headers the
  # consumers compile too, so its import libraries travel PUBLIC.
  target_link_libraries(poko_client_control PUBLIC ws2_32 secur32 crypt32)
elseif(POKO_WITH_OPENSSL)
  find_package(OpenSSL REQUIRED)
  target_link_libraries(poko_client_control PUBLIC OpenSSL::SSL OpenSSL::Crypto)
  target_compile_definitions(poko_client_control PUBLIC POKO_WITH_OPENSSL=1)
endif()
'@

$new1 = @'
if(WIN32)
  # P1 TLS: the Schannel backend of tls_socket.hpp is inline in headers the
  # consumers compile too, so its import libraries travel PUBLIC.
  target_link_libraries(poko_client_control PUBLIC ws2_32 secur32 crypt32)
elseif(POKO_WITH_OPENSSL)
  find_package(OpenSSL REQUIRED)
  target_link_libraries(poko_client_control PUBLIC OpenSSL::SSL OpenSSL::Crypto)
endif()

# P2: the Postgres wire client in pokox_host rides on TlsSocket, so every TU
# that compiles the TLS headers needs the POKO_WITH_OPENSSL macro that picks
# the real backend - not just the client targets that link poko_client_control.
if(POKO_WITH_OPENSSL)
  add_compile_definitions(POKO_WITH_OPENSSL=1)
endif()
'@

$old2 = @'
if(WIN32)
  # P2: host.hpp pulls the Postgres wire client -> TlsSocket -> Schannel.
  target_link_libraries(pokox_host PRIVATE ws2_32 secur32 crypt32)
endif()
'@

$new2 = @'
if(WIN32)
  # P2: host.hpp pulls the Postgres wire client -> TlsSocket -> Schannel.
  target_link_libraries(pokox_host PRIVATE ws2_32 secur32 crypt32)
elseif(POKO_WITH_OPENSSL)
  # P2: the same wire client on Linux needs the OpenSSL link for its TLS
  # transport to Aiven.
  target_link_libraries(pokox_host PRIVATE OpenSSL::SSL OpenSSL::Crypto)
endif()
'@

$old3 = @'
if(WIN32)
  # P2: host.hpp pulls the Postgres wire client -> TlsSocket -> Schannel.
  target_link_libraries(pokox_host_test PRIVATE ws2_32 secur32 crypt32)
endif()
'@

$new3 = @'
if(WIN32)
  # P2: host.hpp pulls the Postgres wire client -> TlsSocket -> Schannel.
  target_link_libraries(pokox_host_test PRIVATE ws2_32 secur32 crypt32)
elseif(POKO_WITH_OPENSSL)
  # P2: the same wire client on Linux needs the OpenSSL link for its TLS
  # transport to Aiven.
  target_link_libraries(pokox_host_test PRIVATE OpenSSL::SSL OpenSSL::Crypto)
endif()
'@

function Replace-Exact([string]$text, [string]$old, [string]$new, [string]$label) {
  # The script file may carry CRLF endings while $text was normalized to LF;
  # normalize the patterns too so exact matching still works.
  $old = $old.Replace("`r`n", "`n")
  $new = $new.Replace("`r`n", "`n")
  $first = $text.IndexOf($old)
  if ($first -lt 0) { throw "patch $label : pattern not found" }
  if ($text.IndexOf($old, $first + 1) -ge 0) { throw "patch $label : pattern not unique" }
  return $text.Remove($first, $old.Length).Insert($first, $new)
}

$text = Replace-Exact $text $old1 $new1 "client-control-block"
$text = Replace-Exact $text $old2 $new2 "host-link-block"
$text = Replace-Exact $text $old3 $new3 "host-test-link-block"

# CRLF-safe write: normalize to CRLF for the Windows checkout
$text = $text.Replace("`n", "`r`n")
[System.IO.File]::WriteAllText((Join-Path (Get-Location) $path), $text, (New-Object System.Text.UTF8Encoding($false)))
"patched"

git diff --stat
git add CMakeLists.txt
git -c user.name="poko-deploy" -c user.email="deploy@local" commit -m "fix(host): define POKO_WITH_OPENSSL for the host build so Postgres TLS works on Linux"
if ($LASTEXITCODE -ne 0) { throw "commit failed ($LASTEXITCODE)" }
git push origin chore/hf-space-pg-connection 2>&1 | ForEach-Object { "$_" }
if ($LASTEXITCODE -ne 0) { throw "push failed ($LASTEXITCODE)" }
"PUSHED"
