#include "poko/platform/vfs.hpp"

#include <algorithm>
#include <array>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <thread>
#include <utility>

namespace poko::platform {
namespace {

VfsError make_error(VfsErrc code, std::string detail) {
  return VfsError{code, std::move(detail)};
}

std::optional<std::pair<VfsRoot, std::string_view>> split_scheme(
    std::string_view path) noexcept {
  constexpr std::array<std::pair<VfsRoot, std::string_view>, 4> kSchemes = {{
      {VfsRoot::app, "app://"},
      {VfsRoot::user, "user://"},
      {VfsRoot::cache, "cache://"},
      {VfsRoot::pkx, "pkx://"},
  }};
  for (const auto& [root, prefix] : kSchemes) {
    if (path.starts_with(prefix)) {
      return std::pair{root, path.substr(prefix.size())};
    }
  }
  return std::nullopt;
}

bool has_path_prefix(const std::filesystem::path& candidate,
                     const std::filesystem::path& base) {
  auto c_it = candidate.begin();
  auto b_it = base.begin();
  for (; b_it != base.end(); ++b_it, ++c_it) {
    if (c_it == candidate.end() || *c_it != *b_it) {
      return false;
    }
  }
  return true;
}

bool is_windows_reserved_device(std::string_view seg) noexcept {
  // Windows strips trailing dots and spaces before resolving a filename.
  while (!seg.empty() && (seg.back() == '.' || seg.back() == ' ')) {
    seg.remove_suffix(1);
  }
  // Strip any trailing extension (Windows treats CON.txt as CON).
  const std::size_t dot = seg.find('.');
  const std::string_view stem = (dot == std::string_view::npos) ? seg : seg.substr(0, dot);
  if (stem.empty() || stem.size() > 4) return false;

  char upper[4]{};
  for (std::size_t i = 0; i < stem.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(stem[i]);
    upper[i] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : static_cast<char>(c);
  }
  const std::string_view u(upper, stem.size());
  if (u == "CON" || u == "PRN" || u == "AUX" || u == "NUL") return true;
  if (u.size() == 4 &&
      (u.starts_with("COM") || u.starts_with("LPT")) &&
      u[3] >= '1' && u[3] <= '9') {
    return true;
  }
  return false;
}

// Normalizes a relative VFS path to forward slashes and rejects any escape
// attempt (null bytes, drive letters, leading slashes, or `..` underflow).
bool canonicalize_relative(std::string_view rel,
                           std::string& out_canonical,
                           VfsError& out_error) {
  if (rel.empty()) {
    out_error = make_error(VfsErrc::invalid_path, "empty relative path");
    return false;
  }
  for (const unsigned char ch : rel) {
    if (ch == '\0' || ch < 0x20) {
      out_error = make_error(VfsErrc::invalid_path, "control char in path");
      return false;
    }
    if (ch == ':') {
      out_error = make_error(VfsErrc::path_escapes_root,
                             "drive or scheme separator in relative path");
      return false;
    }
  }
  if (rel.front() == '/' || rel.front() == '\\') {
    out_error = make_error(VfsErrc::path_escapes_root,
                           "leading slash in relative path");
    return false;
  }

  std::vector<std::string> segments;
  std::size_t i = 0;
  while (i < rel.size()) {
    while (i < rel.size() && (rel[i] == '/' || rel[i] == '\\')) {
      ++i;
    }
    if (i >= rel.size()) break;
    std::size_t j = i;
    while (j < rel.size() && rel[j] != '/' && rel[j] != '\\') {
      ++j;
    }
    const std::string_view seg = rel.substr(i, j - i);
    i = j;

    if (seg == ".") {
      continue;
    }
    if (seg == "..") {
      if (segments.empty()) {
        out_error = make_error(VfsErrc::path_escapes_root,
                               "relative path traverses above root");
        return false;
      }
      segments.pop_back();
      continue;
    }
#ifdef _WIN32
    // Win32 strips trailing dots and spaces from each component, so ".. "
    // reaches the filesystem as ".." while this validator sees an ordinary
    // name; reject it instead of resolving outside the mount.
    if (seg.back() == '.' || seg.back() == ' ') {
      out_error = make_error(VfsErrc::invalid_path,
                             "component ends with a dot or space");
      return false;
    }
#endif
    if (is_windows_reserved_device(seg)) {
      out_error = make_error(VfsErrc::invalid_path,
                             "reserved device name in path");
      return false;
    }
    segments.emplace_back(seg);
  }

  if (segments.empty()) {
    out_error = make_error(VfsErrc::invalid_path, "path resolves to root");
    return false;
  }

  out_canonical.clear();
  for (std::size_t k = 0; k < segments.size(); ++k) {
    if (k > 0) out_canonical.push_back('/');
    out_canonical += segments[k];
  }
  return true;
}

}  // namespace

struct Vfs::Impl {
  struct Job {
    std::string path;
    std::promise<VfsReadResult> promise;
  };

  mutable std::mutex mount_mu;
  std::array<std::optional<std::filesystem::path>, 4> mounts;

  std::mutex queue_mu;
  std::condition_variable queue_cv;
  std::deque<Job> queue;
  std::vector<std::thread> workers;
  bool stopping = false;

  void worker_loop() {
    for (;;) {
      Job job;
      {
        std::unique_lock<std::mutex> lock(queue_mu);
        queue_cv.wait(lock, [this] { return stopping || !queue.empty(); });
        if (stopping && queue.empty()) return;
        job = std::move(queue.front());
        queue.pop_front();
      }
      try {
        job.promise.set_value(read_sync(job.path));
      } catch (...) {
        // Never let an exception escape a worker thread; failing the future
        // (rather than leaving it unfulfilled) keeps get() from throwing
        // future_error at the caller.
        try {
          VfsReadResult failed;
          failed.error = make_error(VfsErrc::io_failed, job.path);
          job.promise.set_value(std::move(failed));
        } catch (...) {
        }
      }
    }
  }

  VfsResolvedPath resolve_impl(std::string_view vfs_path) const {
    VfsResolvedPath result;
    const auto split = split_scheme(vfs_path);
    if (!split.has_value()) {
      result.error = make_error(VfsErrc::unknown_root,
                                "path must start with app://, user://, cache://, or pkx://");
      return result;
    }
    result.root = split->first;

    std::string rel_canonical;
    if (!canonicalize_relative(split->second, rel_canonical, result.error)) {
      return result;
    }

    std::optional<std::filesystem::path> base;
    {
      std::lock_guard<std::mutex> lock(mount_mu);
      base = mounts[static_cast<std::size_t>(result.root)];
    }
    if (!base.has_value()) {
      result.error = make_error(VfsErrc::root_not_mounted,
                                std::string(root_scheme(result.root)) + " is not mounted");
      return result;
    }

    std::filesystem::path candidate = *base / std::filesystem::path(rel_canonical);
    std::error_code ec;
    std::filesystem::path weak = std::filesystem::weakly_canonical(candidate, ec);
    if (ec) {
      result.error = make_error(VfsErrc::io_failed, ec.message());
      return result;
    }
    if (!has_path_prefix(weak, *base)) {
      result.error = make_error(VfsErrc::path_escapes_root,
                                "resolved host path escapes mounted root");
      return result;
    }

    result.canonical_vfs_path = std::string(root_scheme(result.root)) + rel_canonical;
    result.host_path = std::move(weak);
    return result;
  }

  VfsReadResult read_sync(std::string_view vfs_path) const {
    VfsReadResult out;
    VfsResolvedPath resolved = resolve_impl(vfs_path);
    if (resolved.error) {
      out.error = std::move(resolved.error);
      return out;
    }
    std::error_code ec;
    if (!std::filesystem::is_regular_file(resolved.host_path, ec)) {
      out.error = make_error(VfsErrc::not_found, resolved.canonical_vfs_path);
      return out;
    }
    std::ifstream in(resolved.host_path, std::ios::binary | std::ios::ate);
    if (!in) {
      out.error = make_error(VfsErrc::io_failed, "failed opening file for read");
      return out;
    }
    const std::streamoff size = in.tellg();
    if (size < 0) {
      out.error = make_error(VfsErrc::io_failed, "failed querying file size");
      return out;
    }
    out.bytes.resize(static_cast<std::size_t>(size));
    in.seekg(0, std::ios::beg);
    if (size > 0 && !in.read(reinterpret_cast<char*>(out.bytes.data()), size)) {
      out.bytes.clear();
      out.error = make_error(VfsErrc::io_failed, "failed reading file bytes");
      return out;
    }
    return out;
  }
};

Vfs::Vfs(std::size_t io_threads) : impl_(new Impl()) {
  const std::size_t count = std::clamp<std::size_t>(io_threads, 1, 4);
  // Thread construction can throw (EAGAIN under thread exhaustion). Without
  // this guard the workers already running would outlive the failed object and
  // dereference freed state through `this`.
  try {
    impl_->workers.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
      impl_->workers.emplace_back([this] { impl_->worker_loop(); });
    }
  } catch (...) {
    {
      std::lock_guard<std::mutex> lock(impl_->queue_mu);
      impl_->stopping = true;
    }
    impl_->queue_cv.notify_all();
    for (std::thread& t : impl_->workers) {
      if (t.joinable()) t.join();
    }
    delete impl_;
    impl_ = nullptr;
    throw;
  }
}

Vfs::~Vfs() {
  shutdown();
  delete impl_;
  impl_ = nullptr;
}

VfsError Vfs::mount(VfsRoot root, const std::filesystem::path& host_dir) {
  std::error_code ec;
  if (!std::filesystem::exists(host_dir, ec) ||
      !std::filesystem::is_directory(host_dir, ec)) {
    return make_error(VfsErrc::not_found,
                      "mount directory does not exist: " + host_dir.string());
  }
  std::filesystem::path canonical = std::filesystem::canonical(host_dir, ec);
  if (ec) {
    return make_error(VfsErrc::io_failed, ec.message());
  }
  std::lock_guard<std::mutex> lock(impl_->mount_mu);
  impl_->mounts[static_cast<std::size_t>(root)] = std::move(canonical);
  return {};
}

void Vfs::unmount(VfsRoot root) {
  std::lock_guard<std::mutex> lock(impl_->mount_mu);
  impl_->mounts[static_cast<std::size_t>(root)].reset();
}

bool Vfs::is_mounted(VfsRoot root) const {
  std::lock_guard<std::mutex> lock(impl_->mount_mu);
  return impl_->mounts[static_cast<std::size_t>(root)].has_value();
}

VfsResolvedPath Vfs::resolve(std::string_view vfs_path) const {
  return impl_->resolve_impl(vfs_path);
}

VfsReadResult Vfs::read_bytes(std::string_view vfs_path) const {
  return impl_->read_sync(vfs_path);
}

VfsError Vfs::write_bytes(std::string_view vfs_path,
                          std::span<const std::uint8_t> data) const {
  VfsResolvedPath resolved = impl_->resolve_impl(vfs_path);
  if (resolved.error) return resolved.error;
  if (!is_writable_root(resolved.root)) {
    return make_error(VfsErrc::read_only_root,
                      std::string(root_scheme(resolved.root)) + " is read-only");
  }

  std::error_code ec;
  const std::filesystem::path parent = resolved.host_path.parent_path();
  if (!parent.empty()) {
    std::filesystem::create_directories(parent, ec);
    if (ec) return make_error(VfsErrc::io_failed, ec.message());
  }

  // Re-verify after directory creation in case an intermediate component was a link.
  VfsResolvedPath rechecked = impl_->resolve_impl(vfs_path);
  if (rechecked.error) return rechecked.error;

  std::ofstream out(rechecked.host_path, std::ios::binary | std::ios::trunc);
  if (!out) {
    return make_error(VfsErrc::io_failed, "failed opening file for write");
  }
  if (!data.empty()) {
    out.write(reinterpret_cast<const char*>(data.data()),
              static_cast<std::streamsize>(data.size()));
  }
  out.flush();
  if (!out) {
    return make_error(VfsErrc::io_failed, "failed writing file bytes");
  }
  // close() reports deferred failures (disk full, network mount) that the
  // destructor would drop; a caller told "success" must be able to trust that
  // the bytes reached the file.
  out.close();
  if (!out) {
    return make_error(VfsErrc::io_failed, "failed closing file after write");
  }
  return {};
}

bool Vfs::exists(std::string_view vfs_path) const {
  VfsResolvedPath resolved = impl_->resolve_impl(vfs_path);
  if (resolved.error) return false;
  std::error_code ec;
  return std::filesystem::is_regular_file(resolved.host_path, ec);
}

std::future<VfsReadResult> Vfs::read_async(std::string_view vfs_path) {
  std::promise<VfsReadResult> promise;
  std::future<VfsReadResult> future = promise.get_future();
  {
    std::lock_guard<std::mutex> lock(impl_->queue_mu);
    if (impl_->stopping) {
      VfsReadResult res;
      res.error = make_error(VfsErrc::shutting_down, "vfs is shutting down");
      promise.set_value(std::move(res));
      return future;
    }
    impl_->queue.push_back(Impl::Job{std::string(vfs_path), std::move(promise)});
  }
  impl_->queue_cv.notify_one();
  return future;
}

void Vfs::shutdown() {
  if (!impl_) return;
  {
    std::lock_guard<std::mutex> lock(impl_->queue_mu);
    if (impl_->stopping && impl_->workers.empty()) return;
    impl_->stopping = true;
  }
  impl_->queue_cv.notify_all();
  for (std::thread& t : impl_->workers) {
    if (t.joinable()) t.join();
  }
  impl_->workers.clear();
}

}  // namespace poko::platform
