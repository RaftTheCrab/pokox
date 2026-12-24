#include "poko/publish/signing.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

void usage() {
  std::fputs(
      "usage:\n"
      "  poko_publish keygen <key-file>\n"
      "  poko_publish sign <key-file> <version> <payload-file> <payload-relative> <manifest-out>\n",
      stderr);
}

bool write_text(const std::filesystem::path& path, std::string_view text) {
  if (!path.parent_path().empty()) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
  }
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out.write(text.data(), static_cast<std::streamsize>(text.size()));
  return out.good();
}

}  // namespace

int main(int argc, char** argv) {
  const std::vector<std::string> args(argv + 1, argv + argc);

  if (args.size() == 2 && args[0] == "keygen") {
    poko::publish::DeveloperKey key;
    if (!poko::publish::generate_key(key)) {
      std::fputs("keygen failed\n", stderr);
      return 1;
    }
    const std::filesystem::path out = args[1];
    if (!out.parent_path().empty()) {
      std::error_code error;
      std::filesystem::create_directories(out.parent_path(), error);
      if (error) {
        std::fprintf(stderr, "cannot create %s\n", out.parent_path().string().c_str());
        return 1;
      }
    }
    if (!poko::publish::save_key(out, key)) {
      std::fprintf(stderr, "cannot write %s\n", out.string().c_str());
      return 1;
    }
    std::printf("public %s\n", poko::publish::public_key_hex(key).c_str());
    return 0;
  }

  if (args.size() == 6 && args[0] == "sign") {
    const std::optional<poko::publish::DeveloperKey> key = poko::publish::load_key(args[1]);
    if (!key.has_value()) {
      std::fprintf(stderr, "cannot read key %s\n", args[1].c_str());
      return 1;
    }
    const std::optional<std::string> manifest =
        poko::publish::sign_manifest(*key, args[2], args[4], args[3]);
    if (!manifest.has_value()) {
      std::fputs("signing failed (payload unreadable or manifest field invalid)\n", stderr);
      return 1;
    }
    if (!write_text(args[5], *manifest)) {
      std::fprintf(stderr, "cannot write %s\n", args[5].c_str());
      return 1;
    }
    std::printf("signed %s\n", args[5].c_str());
    return 0;
  }

  usage();
  return 2;
}
