#include "poko/publishing/client_latest.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-10 failed: " << message << '\n';
    std::exit(1);
  }
}

ClientBuildRecord build(std::uint64_t position, std::uint64_t min_client_pos,
                        std::string windows_url, std::string apk_url) {
  ClientBuildRecord out;
  out.word = "Wobbly" + std::to_string(position);
  out.word_key = std::string(32, static_cast<char>('a' + position));
  out.position = position;
  out.min_client_pos = min_client_pos;
  out.manifest_cid = std::string(64, static_cast<char>('1' + position));
  out.registry_signature = std::string(128, static_cast<char>('2' + position));
  out.windows_url = std::move(windows_url);
  out.apk_url = std::move(apk_url);
  return out;
}
}  // namespace

int main() {
  const std::vector<ClientBuildRecord> catalog{
      build(1, 0, "https://github.com/RaftTheCrab/PokoX/releases/download/pokox-1/PokoX.exe",
            "https://github.com/RaftTheCrab/PokoX/releases/download/pokox-1/PokoX.apk"),
      build(2, 1, "https://github.com/RaftTheCrab/PokoX/releases/download/pokox-2/PokoX.exe",
            "https://github.com/RaftTheCrab/PokoX/releases/download/pokox-2/PokoX.apk"),
      build(3, 5, "https://github.com/RaftTheCrab/PokoX/releases/download/pokox-3/PokoX.exe",
            "https://github.com/RaftTheCrab/PokoX/releases/download/pokox-3/PokoX.apk")};

  const auto latest = resolve_client_latest(catalog, {ClientPlatform::windows, 1});
  check(latest.ok(), "compatible latest build rejected");
  check(latest.response->position == 2, "wrong compatible position selected");
  check(latest.response->update_available, "newer build not marked as update");
  check(latest.response->installer_url.find("api.github.com") == std::string::npos,
        "client/latest returned a GitHub API URL");

  const auto current = resolve_client_latest(catalog, {ClientPlatform::android, 2});
  check(current.ok() && current.response->position == 2, "current compatible build not returned");
  check(!current.response->update_available, "same-position build marked as update");

  std::vector<ClientBuildRecord> bad = catalog;
  bad[1].windows_url = "https://api.github.com/repos/RaftTheCrab/PokoX/releases/assets/99";
  check(resolve_client_latest(bad, {ClientPlatform::windows, 1}).error ==
            ClientLatestError::endpoint_misconfigured,
        "GitHub API URL accepted");

  check(resolve_client_latest(catalog, {ClientPlatform::windows, 100}).error ==
            ClientLatestError::no_compatible_build,
        "future client position accepted without a build");

  std::cout << "VER-10 client/latest endpoint model passed\n";
}
