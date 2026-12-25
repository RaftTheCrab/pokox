#include "poko/platform/vfs.hpp"

#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

using poko::platform::Vfs;
using poko::platform::VfsErrc;
using poko::platform::VfsError;
using poko::platform::VfsReadResult;
using poko::platform::VfsResolvedPath;
using poko::platform::VfsRoot;

struct TempSandbox {
  std::filesystem::path root;
  std::filesystem::path app_dir;
  std::filesystem::path user_dir;
  std::filesystem::path cache_dir;
  std::filesystem::path pkx_dir;

  TempSandbox() {
    root = std::filesystem::temp_directory_path() / "poko_vfs_test_sandbox";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    app_dir = root / "app";
    user_dir = root / "user";
    cache_dir = root / "cache";
    pkx_dir = root / "pkx";
    std::filesystem::create_directories(app_dir);
    std::filesystem::create_directories(user_dir);
    std::filesystem::create_directories(cache_dir);
    std::filesystem::create_directories(pkx_dir);

    // File outside all four roots to prove escapes cannot reach it.
    std::ofstream secret(root / "outside.txt", std::ios::binary);
    secret << "TOP_SECRET";

    std::ofstream app_file(app_dir / "boot.cfg", std::ios::binary);
    app_file << "app_ok";

    std::ofstream pkx_file(pkx_dir / "arena.pkx", std::ios::binary);
    pkx_file << "pkx_ok";
  }

  ~TempSandbox() {
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
  }
};

void test_four_roots_and_canonicalization(const TempSandbox& sb) {
  Vfs vfs(2);
  assert(!vfs.is_mounted(VfsRoot::app));
  assert(!vfs.mount(VfsRoot::app, sb.app_dir));
  assert(!vfs.mount(VfsRoot::user, sb.user_dir));
  assert(!vfs.mount(VfsRoot::cache, sb.cache_dir));
  assert(!vfs.mount(VfsRoot::pkx, sb.pkx_dir));
  assert(vfs.is_mounted(VfsRoot::app));
  assert(vfs.is_mounted(VfsRoot::user));
  assert(vfs.is_mounted(VfsRoot::cache));
  assert(vfs.is_mounted(VfsRoot::pkx));

  // Forward-slash canonicalization + safe intra-root `..` normalization.
  const VfsResolvedPath r1 = vfs.resolve("app://sub\\..\\./boot.cfg");
  assert(!r1.error);
  assert(r1.canonical_vfs_path == "app://boot.cfg");
  assert(vfs.exists("app://boot.cfg"));
  assert(vfs.exists("pkx://arena.pkx"));

  const VfsReadResult app_bytes = vfs.read_bytes("app://boot.cfg");
  assert(!app_bytes.error);
  assert(std::string(app_bytes.bytes.begin(), app_bytes.bytes.end()) == "app_ok");

  const VfsReadResult pkx_bytes = vfs.read_bytes("pkx://arena.pkx");
  assert(!pkx_bytes.error);
  assert(std::string(pkx_bytes.bytes.begin(), pkx_bytes.bytes.end()) == "pkx_ok");
}

void test_no_path_escapes_root(const TempSandbox& sb) {
  Vfs vfs(1);
  assert(!vfs.mount(VfsRoot::app, sb.app_dir));
  assert(!vfs.mount(VfsRoot::user, sb.user_dir));
  assert(!vfs.mount(VfsRoot::cache, sb.cache_dir));
  assert(!vfs.mount(VfsRoot::pkx, sb.pkx_dir));

  const char* escape_paths[] = {
      "user://../outside.txt",
      "user://sub/../../outside.txt",
      "app://..\\outside.txt",
      "cache:///outside.txt",
      "cache://\\outside.txt",
      "user://C:/outside.txt",
      "user://C:",
      "user://C:\\outside.txt",
      "user://C:outside.txt",
      "pkx://a/../../outside.txt",
  };
  for (const char* p : escape_paths) {
    const VfsResolvedPath res = vfs.resolve(p);
    assert(res.error);
    assert(res.error.code == VfsErrc::path_escapes_root);
    assert(!vfs.exists(p));
    const VfsReadResult read_res = vfs.read_bytes(p);
    assert(read_res.error);
    assert(read_res.error.code == VfsErrc::path_escapes_root);
  }

  // Unknown schemes & invalid paths.
  assert(vfs.resolve("file://outside.txt").error.code == VfsErrc::unknown_root);
  assert(vfs.resolve("outside.txt").error.code == VfsErrc::unknown_root);
  assert(vfs.resolve("C:foo").error.code == VfsErrc::unknown_root);
  assert(vfs.resolve("user://").error.code == VfsErrc::invalid_path);
  assert(vfs.resolve("user://.").error.code == VfsErrc::invalid_path);
  assert(vfs.resolve(std::string_view("user://a\0b", 10)).error.code ==
         VfsErrc::invalid_path);
  assert(vfs.resolve("user://CON").error.code == VfsErrc::invalid_path);
  assert(vfs.resolve("user://CON.").error.code == VfsErrc::invalid_path);
  assert(vfs.resolve("user://CON ").error.code == VfsErrc::invalid_path);
  assert(vfs.resolve("user://nul.txt").error.code == VfsErrc::invalid_path);
  assert(vfs.resolve("cache://sub/COM1").error.code == VfsErrc::invalid_path);
  assert(vfs.resolve("user://lpt9.bin").error.code == VfsErrc::invalid_path);

  // Unmounted root fails cleanly.
  vfs.unmount(VfsRoot::cache);
  assert(vfs.resolve("cache://chunk.bin").error.code ==
         VfsErrc::root_not_mounted);
}

void test_read_only_and_writable_roots(const TempSandbox& sb) {
  Vfs vfs(1);
  assert(!vfs.mount(VfsRoot::app, sb.app_dir));
  assert(!vfs.mount(VfsRoot::user, sb.user_dir));
  assert(!vfs.mount(VfsRoot::cache, sb.cache_dir));
  assert(!vfs.mount(VfsRoot::pkx, sb.pkx_dir));

  const std::vector<std::uint8_t> payload = {'h', 'e', 'l', 'l', 'o'};
  assert(vfs.write_bytes("app://hack.txt", payload).code ==
         VfsErrc::read_only_root);
  assert(vfs.write_bytes("pkx://hack.txt", payload).code ==
         VfsErrc::read_only_root);

  assert(!vfs.write_bytes("user://saves/slot1.dat", payload));
  assert(vfs.exists("user://saves/slot1.dat"));
  const VfsReadResult read_back = vfs.read_bytes("user://saves\\slot1.dat");
  assert(!read_back.error);
  assert(read_back.bytes == payload);

  assert(!vfs.write_bytes("cache://chunks/01.bin", payload));
  assert(vfs.exists("cache://chunks/01.bin"));
}

void test_async_io_and_shutdown(const TempSandbox& sb) {
  Vfs vfs(2);
  assert(!vfs.mount(VfsRoot::app, sb.app_dir));
  assert(!vfs.mount(VfsRoot::user, sb.user_dir));

  auto f1 = vfs.read_async("app://boot.cfg");
  auto f2 = vfs.read_async("user://../outside.txt");
  auto f3 = vfs.read_async("user://missing.bin");

  const VfsReadResult r1 = f1.get();
  assert(!r1.error);
  assert(std::string(r1.bytes.begin(), r1.bytes.end()) == "app_ok");

  const VfsReadResult r2 = f2.get();
  assert(r2.error.code == VfsErrc::path_escapes_root);

  const VfsReadResult r3 = f3.get();
  assert(r3.error.code == VfsErrc::not_found);

  // Fire-and-forget: dropping the future without calling get() must not crash.
  {
    auto dropped = vfs.read_async("app://boot.cfg");
    (void)dropped;
  }

  vfs.shutdown();
  auto f4 = vfs.read_async("app://boot.cfg");
  assert(f4.get().error.code == VfsErrc::shutting_down);
}

}  // namespace

int main() {
  TempSandbox sb;
  test_four_roots_and_canonicalization(sb);
  test_no_path_escapes_root(sb);
  test_read_only_and_writable_roots(sb);
  test_async_io_and_shutdown(sb);
  std::cout << "vfs_test: all checks passed\n";
  return 0;
}
