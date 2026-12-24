# Redo the CMake TLS fix with correct UTF-8 handling.
# The first attempt read the UTF-8 file as ANSI and re-encoded it, mangling
# every em-dash in comments. This restores the pristine file, re-applies the
# same three functional edits reading/writing UTF-8, amends the commit and
# force-with-lease pushes.
$ErrorActionPreference = "Stop"
Set-Location "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"

# 1. Restore the pristine file from the base commit.
git checkout origin/release/p0-two-client -- CMakeLists.txt
if ($LASTEXITCODE -ne 0) { throw "checkout failed ($LASTEXITCODE)" }

$path = Join-Path (Get-Location) "CMakeLists.txt"
# Read as UTF-8 explicitly (PS 5.1 defaults to ANSI for files without a BOM).
$text = [System.IO.File]::ReadAllText($path, [System.Text.Encoding]::UTF8)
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

# Write back as UTF-8 (no BOM), CRLF endings to match the checkout.
$text = $text.Replace("`n", "`r`n")
[System.IO.File]::WriteAllText($path, $text, (New-Object System.Text.UTF8Encoding($false)))
"patched"

Set-Location "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
git diff --stat -- CMakeLists.txt
git add CMakeLists.txt
git -c user.name="poko-deploy" -c user.email="deploy@local" commit --amend -m "fix(host): define POKO_WITH_OPENSSL for the host build so Postgres TLS works on Linux"
if ($LASTEXITCODE -ne 0) { throw "amend failed ($LASTEXITCODE)" }
$sha = git rev-parse HEAD
"amended_head=$sha"
