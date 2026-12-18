Set-Location "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
$t = Get-Content CMakeLists.txt -Raw
"len=" + $t.Length
"crlf_present=" + $t.Contains([string][char]13)
$probe = "elseif(POKO_WITH_OPENSSL)"
"probe_idx=" + $t.IndexOf($probe)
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
"old1_idx=" + $t.IndexOf($old1)
# Show the exact bytes around the elseif line
$idx = $t.IndexOf($probe)
if ($idx -ge 0) {
  $seg = $t.Substring([Math]::Max(0, $idx - 40), 200)
  ($seg.ToCharArray() | ForEach-Object { [int]$_ }) -join ","
}
