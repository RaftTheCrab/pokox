#include "poko/shell/save_store.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string_view>

namespace poko::shell {
namespace {

std::string escape_json(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 8);
  for (const char ch : text) {
    switch (ch) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (static_cast<unsigned char>(ch) < 0x20) {
          out += '?';
        } else {
          out += ch;
        }
        break;
    }
  }
  return out;
}

// Minimal reader for the flat file this module writes: find the key, then read
// the literal that follows. Unknown keys are ignored, so a newer save still
// loads in an older build.
std::string_view string_field(std::string_view json, std::string_view key) {
  const std::string needle = "\"" + std::string(key) + "\":\"";
  std::size_t at = json.find(needle);
  if (at == std::string_view::npos) return {};
  at += needle.size();
  std::string value;
  while (at < json.size() && json[at] != '"') {
    if (json[at] == '\\' && at + 1 < json.size()) ++at;
    value += json[at];
    ++at;
  }
  return value;
}

bool bool_field(std::string_view json, std::string_view key, bool fallback) {
  const std::string needle = "\"" + std::string(key) + "\":";
  const std::size_t at = json.find(needle);
  if (at == std::string_view::npos) return fallback;
  return json.substr(at + needle.size()).starts_with("true");
}

float float_field(std::string_view json, std::string_view key, float fallback) {
  const std::string needle = "\"" + std::string(key) + "\":";
  const std::size_t at = json.find(needle);
  if (at == std::string_view::npos) return fallback;
  std::size_t cursor = at + needle.size();
  while (cursor < json.size() && (json[cursor] == ' ' || json[cursor] == '\t')) ++cursor;
  const std::string text(json.substr(cursor, 32));
  try {
    std::size_t used = 0;
    const float value = std::stof(text, &used);
    if (used == 0 || !std::isfinite(value)) return fallback;
    return std::clamp(value, 0.0f, 1.0f);
  } catch (...) {
    return fallback;
  }
}

int int_field(std::string_view json, std::string_view key, int fallback) {
  const std::string needle = "\"" + std::string(key) + "\":";
  const std::size_t at = json.find(needle);
  if (at == std::string_view::npos) return fallback;
  std::size_t cursor = at + needle.size();
  bool negative = false;
  if (cursor < json.size() && json[cursor] == '-') {
    negative = true;
    ++cursor;
  }
  int value = 0;
  bool any = false;
  while (cursor < json.size() && json[cursor] >= '0' && json[cursor] <= '9') {
    value = value * 10 + (json[cursor] - '0');
    any = true;
    ++cursor;
  }
  if (!any) return fallback;
  return negative ? -value : value;
}

}  // namespace

std::string serialize_save(const SaveData& data) {
  std::ostringstream out;
  out << "{\n";
  out << "  \"version\": 1,\n";
  out << "  \"name\": \"" << escape_json(data.name) << "\",\n";
  out << "  \"best_score\": " << data.best_score << ",\n";
  out << "  \"camera_tracking\": " << (data.camera_tracking ? "true" : "false") << ",\n";
  out << "  \"difficulty\": " << data.difficulty << ",\n";
  out << "  \"master_volume\": " << data.master_volume << ",\n";
  out << "  \"music_volume\": " << data.music_volume << ",\n";
  out << "  \"sfx_volume\": " << data.sfx_volume << ",\n";
  out << "  \"ui_volume\": " << data.ui_volume << "\n";
  out << "}\n";
  return out.str();
}

SaveData parse_save(std::string_view json) {
  SaveData data;
  if (const auto name = string_field(json, "name"); !name.empty()) {
    data.name.assign(name.data(), name.size());
    if (data.name.size() > 24) data.name.resize(24);
  }
  data.best_score = std::max(0, int_field(json, "best_score", data.best_score));
  data.camera_tracking = bool_field(json, "camera_tracking", data.camera_tracking);
  data.difficulty = int_field(json, "difficulty", data.difficulty);
  if (data.difficulty < 0) data.difficulty = 0;
  if (data.difficulty > 2) data.difficulty = 2;
  data.master_volume = float_field(json, "master_volume", data.master_volume);
  data.music_volume = float_field(json, "music_volume", data.music_volume);
  data.sfx_volume = float_field(json, "sfx_volume", data.sfx_volume);
  data.ui_volume = float_field(json, "ui_volume", data.ui_volume);
  return data;
}

SaveStore SaveStore::default_location() {
  if (const char* local = std::getenv("LOCALAPPDATA"); local != nullptr && *local != '\0') {
    return SaveStore(std::filesystem::path(local) / "PokoX" / "save.json");
  }
  return SaveStore(std::filesystem::path("save.json"));
}

SaveData SaveStore::load() const {
  std::ifstream file(path_, std::ios::binary);
  if (!file) return SaveData{};
  std::ostringstream buffer;
  buffer << file.rdbuf();
  return parse_save(buffer.str());
}

bool SaveStore::save(const SaveData& data, std::string* out_error) const {
  std::error_code error_code;
  if (path_.has_parent_path()) {
    std::filesystem::create_directories(path_.parent_path(), error_code);
  }
  std::filesystem::path temporary = path_;
  temporary += ".tmp";
  {
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    if (!file) {
      if (out_error != nullptr) *out_error = "cannot open " + temporary.string();
      return false;
    }
    file << serialize_save(data);
    if (!file.good()) {
      if (out_error != nullptr) *out_error = "cannot write " + temporary.string();
      return false;
    }
  }
  std::filesystem::rename(temporary, path_, error_code);
  if (error_code) {
    if (out_error != nullptr) *out_error = error_code.message();
    return false;
  }
  return true;
}

}  // namespace poko::shell
