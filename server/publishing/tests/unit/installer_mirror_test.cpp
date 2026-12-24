#include "poko/publishing/installer_mirror.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-12 failed: " << message << '\n';
    std::exit(1);
  }
}

const std::vector<std::uint8_t> kRegistryKey{0x52, 0x45, 0x47, 0x2d, 0x6d, 0x69, 0x72, 0x72};

std::string sign(std::string_view text) {
  const auto mac = poko::net::hmac_sha256(
      kRegistryKey, reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
  return installer_hex(mac);
}

bool verify(std::string_view text, std::string_view signature) { return sign(text) == signature; }

struct FakeNetwork {
  bool github_up{true};
  bool mirror_up{true};
  std::vector<std::uint8_t> github_bytes;
  std::vector<std::uint8_t> mirror_bytes;
  std::vector<InstallerSource> calls;

  FetchOutcome operator()(InstallerSource source, std::string_view) {
    calls.push_back(source);
    if (source == InstallerSource::github) {
      return github_up ? FetchOutcome{true, github_bytes} : FetchOutcome{};
    }
    return mirror_up ? FetchOutcome{true, mirror_bytes} : FetchOutcome{};
  }
};
}  // namespace

int main() {
  std::vector<std::uint8_t> installer(2048);
  for (std::size_t i = 0; i < installer.size(); ++i) {
    installer[i] = static_cast<std::uint8_t>((i * 13u + 5u) & 0xFFu);
  }

  InstallerDescriptor d;
  d.word = "Update!";
  d.word_key = "fedcba9876543210fedcba9876543210";
  d.position = 3;
  d.platform = "android";
  d.size = installer.size();
  d.sha256 = bytes_sha256_hex(installer);
  d.registry_signature = sign(installer_signed_text(d));

  check(r2_installer_uri(d.sha256, "PokoX.apk") ==
            "r2://poko-games/installers/" + d.sha256 + "/PokoX.apk",
        "mirror key is not content-addressed");

  const MirrorLocation location{
      "https://github.com/RaftTheCrab/PokoX/releases/download/pokox-3-" + d.word_key + "/PokoX.apk",
      "https://cdn.pokox.example/" + r2_installer_key(d.sha256, "PokoX.apk")};

  // Normal day: GitHub answers, the mirror is never touched.
  {
    FakeNetwork net;
    net.github_bytes = installer;
    net.mirror_bytes = installer;
    auto fetch = [&net](InstallerSource s, std::string_view u) { return net(s, u); };
    const auto r = fetch_installer_with_fallback(d, location, fetch, verify);
    check(r.ok() && r.served_by == InstallerSource::github, "GitHub not preferred");
    check(net.calls.size() == 1, "mirror contacted while GitHub was up");
    check(r.bytes == installer, "served bytes differ");
  }

  // GitHub outage: the mirror serves the identical, verified binary.
  {
    FakeNetwork net;
    net.github_up = false;
    net.mirror_bytes = installer;
    auto fetch = [&net](InstallerSource s, std::string_view u) { return net(s, u); };
    const auto r = fetch_installer_with_fallback(d, location, fetch, verify);
    check(r.ok() && r.served_by == InstallerSource::r2_mirror, "mirror did not serve during outage");
    check(r.attempts.size() == 2 && !r.attempts[0].reachable && r.attempts[1].reachable,
          "attempt audit wrong");
    check(r.bytes == installer, "mirror bytes differ");
  }

  // GitHub serves a corrupted copy: skip it, take the mirror's good copy.
  {
    FakeNetwork net;
    net.github_bytes = installer;
    net.github_bytes[100] ^= 0x80;
    net.mirror_bytes = installer;
    auto fetch = [&net](InstallerSource s, std::string_view u) { return net(s, u); };
    const auto r = fetch_installer_with_fallback(d, location, fetch, verify);
    check(r.ok() && r.served_by == InstallerSource::r2_mirror, "corrupt GitHub copy not skipped");
    check(r.attempts[0].verify == InstallerVerifyError::hash_mismatch, "corruption reason not recorded");
  }

  // Compromised mirror during an outage: a tampered mirror copy never installs.
  {
    FakeNetwork net;
    net.github_up = false;
    net.mirror_bytes = installer;
    net.mirror_bytes.push_back(0x00);
    auto fetch = [&net](InstallerSource s, std::string_view u) { return net(s, u); };
    const auto r = fetch_installer_with_fallback(d, location, fetch, verify);
    check(!r.ok() && r.error == MirrorFetchError::all_sources_failed, "tampered mirror installed");
    check(r.bytes.empty() && !r.served_by.has_value(), "bytes leaked on failure");
    check(r.attempts[1].verify == InstallerVerifyError::size_mismatch, "mirror tamper reason wrong");
  }

  // Both down: clean failure, no install.
  {
    FakeNetwork net;
    net.github_up = false;
    net.mirror_up = false;
    auto fetch = [&net](InstallerSource s, std::string_view u) { return net(s, u); };
    const auto r = fetch_installer_with_fallback(d, location, fetch, verify);
    check(r.error == MirrorFetchError::all_sources_failed && r.attempts.size() == 2,
          "double outage not reported");
  }

  std::cout << "VER-12 R2 installer mirror fallback passed\n";
}
