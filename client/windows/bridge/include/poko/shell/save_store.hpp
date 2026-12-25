#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace poko::shell {

// RC-1 criterion 4: the local save. The server (backend/service) owns save
// truth once the account path is live; this file is the offline cache the demo
// boots from, written atomically and read back at start.
struct SaveData {
  std::string name = "Player";
  int best_score = 0;
  bool camera_tracking = true;
  int difficulty = 1;  // 0 easy, 1 normal, 2 hard
  // A2: persisted audio bus volumes, 0.0 .. 1.0 (applied to AudioMixer on boot).
  float master_volume = 1.0f;
  float music_volume = 1.0f;
  float sfx_volume = 1.0f;
  float ui_volume = 1.0f;
};

class SaveStore {
 public:
  // %LOCALAPPDATA%/PokoX/save.json on Windows, the exe folder elsewhere.
  static SaveStore default_location();

  explicit SaveStore(std::filesystem::path path) : path_(std::move(path)) {}

  // Missing or corrupt files load defaults, never an error screen.
  [[nodiscard]] SaveData load() const;
  // Writes to a sibling `.tmp` then renames, so a crash mid-write cannot
  // truncate the previous save.
  [[nodiscard]] bool save(const SaveData& data, std::string* out_error) const;

  [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

 private:
  std::filesystem::path path_;
};

// Exposed for the headless check: stable JSON that load() reads back.
[[nodiscard]] std::string serialize_save(const SaveData& data);
[[nodiscard]] SaveData parse_save(std::string_view json);

}  // namespace poko::shell
