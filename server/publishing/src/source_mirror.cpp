#include "poko/publishing/source_mirror.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::publishing {
namespace {

constexpr std::size_t kCidLength = 64;
constexpr char kHex[] = "0123456789abcdef";
constexpr char kUpperHex[] = "0123456789ABCDEF";

bool is_lower_hex_exact(std::string_view text, std::size_t length) {
  if (text.size() != length) return false;
  for (char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

bool is_lower_hex(std::string_view text) {
  if (text.empty() || text.size() % 2 != 0) return false;
  for (char c : text) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

int upper_hex_digit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool needs_ref_escape(unsigned char c) {
  if (c < 0x20 || c == 0x7F) return true; // ASCII controls
  switch (c) {
    case '%':
    case '?':
    case '*':
    case '[':
    case ']':
    case '^':
    case '~':
    case ':':
    case '\\':
    case ' ':
      return true;
    default:
      return false;
  }
}

bool is_owner_char(unsigned char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '-';
}

bool is_repo_char(unsigned char c) {
  return is_owner_char(c) || c == '_' || c == '.';
}

bool valid_owner(std::string_view owner) {
  if (owner.empty() || owner.size() > 39) return false;
  if (owner.front() == '-' || owner.back() == '-') return false;
  for (char c : owner) {
    if (!is_owner_char(static_cast<unsigned char>(c))) return false;
  }
  return true;
}

bool valid_repo(std::string_view repo) {
  if (repo.empty() || repo.size() > 100) return false;
  if (repo.front() == '.' || repo.back() == '.') return false;
  if (repo.find("..") != std::string_view::npos) return false;
  for (char c : repo) {
    if (!is_repo_char(static_cast<unsigned char>(c))) return false;
  }
  return true;
}

std::string json_escape(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 8);
  for (char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (byte < 0x20) {
          out += "\\u00";
          out.push_back(kHex[byte >> 4]);
          out.push_back(kHex[byte & 0xF]);
        } else {
          out.push_back(c);
        }
        break;
    }
  }
  return out;
}

}  // namespace

std::string_view name(MirrorError error) {
  static constexpr std::string_view kNames[] = {
      "none",          "invalid_word", "invalid_cid",
      "invalid_signature", "invalid_owner", "tag_too_long",
  };
  const auto index = static_cast<std::size_t>(error);
  if (index >= std::size(kNames)) return "unknown";
  return kNames[index];
}

std::string_view studio_explanation(MirrorError error) {
  switch (error) {
    case MirrorError::none:
      return {};
    case MirrorError::invalid_word:
      return "A mirrored release needs a word of 1-96 bytes that is legal in a git tag.";
    case MirrorError::invalid_cid:
      return "A mirrored source or manifest cid must be 64 lowercase hex characters.";
    case MirrorError::invalid_signature:
      return "The detached registry signature must be non-empty lowercase hex.";
    case MirrorError::invalid_owner:
      return "The mirror owner or repository name is not a valid GitHub name.";
    case MirrorError::tag_too_long:
      return "The encoded release tag is longer than the mirror tag cap allows.";
  }
  return "The mirror plan was refused for an unknown reason.";
}

std::string encode_release_tag(std::string_view word) {
  std::string out;
  out.reserve(word.size() + 8);
  for (char c : word) {
    const auto byte = static_cast<unsigned char>(c);
    if (needs_ref_escape(byte)) {
      out.push_back('%');
      out.push_back(kUpperHex[byte >> 4]);
      out.push_back(kUpperHex[byte & 0xF]);
    } else {
      out.push_back(c);
    }
  }
  return out;
}

std::optional<std::string> decode_release_tag(std::string_view tag) {
  std::string out;
  out.reserve(tag.size());
  for (std::size_t i = 0; i < tag.size(); ++i) {
    if (tag[i] != '%') {
      if (needs_ref_escape(static_cast<unsigned char>(tag[i]))) return std::nullopt;
      out.push_back(tag[i]);
      continue;
    }
    if (i + 2 >= tag.size()) return std::nullopt;
    const int high = upper_hex_digit(tag[i + 1]);
    const int low = upper_hex_digit(tag[i + 2]);
    if (high < 0 || low < 0) return std::nullopt;
    const auto byte = static_cast<unsigned char>(high * 16 + low);
    // Only the escapes the encoder emits are valid, so the mapping stays
    // bijective.
    if (!needs_ref_escape(byte)) return std::nullopt;
    out.push_back(static_cast<char>(byte));
    i += 2;
  }
  return out;
}

MirrorPlan plan_source_mirror(const MirrorRequest& request) {
  MirrorPlan plan;
  if (!valid_owner(request.owner) || !valid_repo(request.repo)) {
    plan.error = MirrorError::invalid_owner;
    return plan;
  }
  if (request.game_id.empty()) {
    plan.error = MirrorError::invalid_word;
    return plan;
  }
  if (request.word.empty() || request.word.size() > 96 ||
      request.word.find('.') != std::string::npos) {
    // Words have no '.', and the '.' exclusion keeps ".." and ".lock" ref
    // rules untouchable without further encoding.
    plan.error = MirrorError::invalid_word;
    return plan;
  }
  if (!is_lower_hex_exact(request.source_cid, kCidLength) ||
      !is_lower_hex_exact(request.manifest_cid, kCidLength)) {
    plan.error = MirrorError::invalid_cid;
    return plan;
  }
  if (!is_lower_hex(request.registry_sig)) {
    plan.error = MirrorError::invalid_signature;
    return plan;
  }
  plan.owner = request.owner;
  plan.repo = request.repo;
  plan.game_id = request.game_id;
  plan.word = request.word;
  plan.tag = encode_release_tag(request.word);
  if (plan.tag.size() > kMaxMirrorTagLength) {
    plan.error = MirrorError::tag_too_long;
    return plan;
  }
  plan.title = request.word;

  const std::string& tag = plan.tag;
  plan.assets.push_back({tag + ".source", request.source_cid, request.source_size});
  plan.assets.push_back(
      {tag + ".manifest.cbor", request.manifest_cid, request.manifest_size});

  std::string body;
  body += "Source mirror of " + request.game_id + " release " + request.word + ".\n";
  body += "position: " + std::to_string(request.position) + "\n";
  body += "word: " + request.word + "\n";
  body += "source: " + request.source_cid + "\n";
  body += "manifest: " + request.manifest_cid + "\n";
  body += "published: " + std::to_string(request.published_at) + "\n";
  plan.body = body;

  std::string assets;
  assets += '[';
  for (std::size_t i = 0; i < plan.assets.size(); ++i) {
    if (i != 0) assets += ',';
    assets += "{\"name\":\"" + json_escape(plan.assets[i].name) +
              "\",\"cid\":\"" + json_escape(plan.assets[i].cid) +
              "\",\"size\":" + std::to_string(plan.assets[i].size) + "}";
  }
  assets += ']';
  plan.dispatch_payload =
      "{\"ref\":\"main\",\"inputs\":{\"owner\":\"" + json_escape(plan.owner) +
      "\",\"repo\":\"" + json_escape(plan.repo) + "\",\"tag\":\"" +
      json_escape(plan.tag) + "\",\"title\":\"" + json_escape(plan.title) +
      "\",\"body\":\"" + json_escape(plan.body) + "\",\"assets\":\"" +
      json_escape(assets) + "\",\"registry_sig\":\"" +
      json_escape(request.registry_sig) + "\"}}";
  return plan;
}

}  // namespace poko::publishing
