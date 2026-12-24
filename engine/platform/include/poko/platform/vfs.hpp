#pragma once

#include <cstdint>
#include <filesystem>
#include <future>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::platform {

// ENG-34: Virtual filesystem with four roots (spec 21 "Filesystem abstraction"):
//   - app://   installed binary/data (read-only)
//   - user://  writable settings and saves
//   - cache:// writable evictable chunks
//   - pkx://   mounted game package (read-only)
// Paths are canonicalized to forward slashes and cannot escape their root.
enum class VfsRoot : std::uint8_t {
  app = 0,
  user = 1,
  cache = 2,
  pkx = 3,
};

enum class VfsErrc : std::uint8_t {
  ok = 0,
  invalid_path,
  unknown_root,
  root_not_mounted,
  path_escapes_root,
  read_only_root,
  not_found,
  io_failed,
  shutting_down,
};

struct VfsError {
  VfsErrc code = VfsErrc::ok;
  std::string detail;

  [[nodiscard]] explicit operator bool() const noexcept {
    return code != VfsErrc::ok;
  }
};

struct VfsReadResult {
  std::vector<std::uint8_t> bytes;
  VfsError error;
};

struct VfsResolvedPath {
  VfsRoot root = VfsRoot::app;
  std::string canonical_vfs_path;
  std::filesystem::path host_path;
  VfsError error;
};

class Vfs {
 public:
  // Constructs a VFS with `io_threads` background IO workers (clamped 1..4).
  explicit Vfs(std::size_t io_threads = 2);
  ~Vfs();

  Vfs(const Vfs&) = delete;
  Vfs& operator=(const Vfs&) = delete;

  // Mounts `host_dir` as `root`; `host_dir` must exist and be a directory.
  [[nodiscard]] VfsError mount(VfsRoot root,
                               const std::filesystem::path& host_dir);

  // Unmounts `root`.
  void unmount(VfsRoot root);

  // Returns true if `root` is currently mounted.
  [[nodiscard]] bool is_mounted(VfsRoot root) const;

  // Canonicalizes `vfs_path` to forward slashes and resolves it inside `root`.
  [[nodiscard]] VfsResolvedPath resolve(std::string_view vfs_path) const;

  // Reads an entire file synchronously.
  [[nodiscard]] VfsReadResult read_bytes(std::string_view vfs_path) const;

  // Writes `data` synchronously to a writable root (`user://` or `cache://`).
  [[nodiscard]] VfsError write_bytes(std::string_view vfs_path,
                                     std::span<const std::uint8_t> data) const;

  // Returns true if `vfs_path` resolves cleanly and names an existing file.
  [[nodiscard]] bool exists(std::string_view vfs_path) const;

  // Queues an asynchronous file read on the IO worker pool.
  [[nodiscard]] std::future<VfsReadResult> read_async(std::string_view vfs_path);

  // Drains pending async IO tasks and stops worker threads.
  void shutdown();

 private:
  struct Impl;
  Impl* impl_ = nullptr;
};

// Returns true if `root` permits writes (`user://` and `cache://`).
[[nodiscard]] constexpr bool is_writable_root(VfsRoot root) noexcept {
  return root == VfsRoot::user || root == VfsRoot::cache;
}

// Returns the canonical scheme prefix (e.g. "app://") for `root`.
[[nodiscard]] constexpr std::string_view root_scheme(VfsRoot root) noexcept {
  switch (root) {
    case VfsRoot::app: return "app://";
    case VfsRoot::user: return "user://";
    case VfsRoot::cache: return "cache://";
    case VfsRoot::pkx: return "pkx://";
  }
  return "";
}

}  // namespace poko::platform
