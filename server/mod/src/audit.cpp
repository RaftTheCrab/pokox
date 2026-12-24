// MOD-02: append-only audit and deterministic export.
#include "poko/mod/audit.hpp"

#include "poko/net/frame.hpp"

#include <array>
#include <utility>

namespace poko::moderation {
namespace {

std::string to_hex(const std::vector<std::uint8_t>& bytes) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(bytes.size() * 2);
  for (const std::uint8_t byte : bytes) {
    out.push_back(kDigits[byte >> 4]);
    out.push_back(kDigits[byte & 0x0F]);
  }
  return out;
}

std::string sha256_hex(std::string_view text) {
  const auto* data = reinterpret_cast<const std::uint8_t*>(text.data());
  return to_hex(net::Sha256::digest(data, text.size()));
}

std::string json_escape(std::string_view text) {
  std::string out;
  out.reserve(text.size() + 2);
  for (const char raw : text) {
    const auto byte = static_cast<unsigned char>(raw);
    switch (raw) {
      case '"':
        out.append("\\\"");
        break;
      case '\\':
        out.append("\\\\");
        break;
      case '\n':
        out.append("\\n");
        break;
      case '\r':
        out.append("\\r");
        break;
      case '\t':
        out.append("\\t");
        break;
      default:
        if (byte < 0x20) {
          static constexpr char kDigits[] = "0123456789abcdef";
          out.append("\\u00");
          out.push_back(kDigits[byte >> 4]);
          out.push_back(kDigits[byte & 0x0F]);
        } else {
          out.push_back(raw);
        }
    }
  }
  return out;
}

std::string entry_line(const AuditEntry& entry) {
  std::string line;
  line.reserve(96 + entry.actor.size() + entry.action.size() +
               entry.subject.size() + entry.detail.size());
  line.append("{\"seq\":");
  line.append(std::to_string(entry.sequence));
  line.append(",\"at\":");
  line.append(std::to_string(entry.recorded_at));
  line.append(",\"actor\":\"");
  line.append(json_escape(entry.actor));
  line.append("\",\"action\":\"");
  line.append(json_escape(entry.action));
  line.append("\",\"subject\":\"");
  line.append(json_escape(entry.subject));
  line.append("\",\"detail\":\"");
  line.append(json_escape(entry.detail));
  line.append("\"}\n");
  return line;
}

AuditAppendResult reject(AuditError error) {
  AuditAppendResult result;
  result.error = error;
  return result;
}

}  // namespace

std::string_view name(AuditError error) {
  static constexpr std::array<std::string_view, 6> kNames{
      "none", "empty_actor", "empty_action", "empty_subject", "clock_regressed",
      "range_reversed",
  };
  const auto index = static_cast<std::size_t>(error);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string_view studio_explanation(AuditError error) {
  switch (error) {
    case AuditError::none:
      return {};
    case AuditError::empty_actor:
      return "An audit row must name the actor that caused it.";
    case AuditError::empty_action:
      return "An audit row must name the action.";
    case AuditError::empty_subject:
      return "An audit row must name its subject.";
    case AuditError::clock_regressed:
      return "The server clock moved backwards; fix the clock before appending.";
    case AuditError::range_reversed:
      return "The export range ends before it starts.";
  }
  return {"Unrecognised audit error."};
}

AuditAppendResult ImmutableAuditLog::append(std::string_view actor,
                                            std::string_view action,
                                            std::string_view subject,
                                            std::string_view detail,
                                            std::uint64_t now) {
  if (actor.empty()) return reject(AuditError::empty_actor);
  if (action.empty()) return reject(AuditError::empty_action);
  if (subject.empty()) return reject(AuditError::empty_subject);
  if (!entries_.empty() && now < entries_.back().recorded_at) {
    return reject(AuditError::clock_regressed);
  }

  AuditEntry entry;
  entry.sequence = entries_.empty() ? 1 : entries_.back().sequence + 1;
  entry.actor = std::string(actor);
  entry.action = std::string(action);
  entry.subject = std::string(subject);
  entry.detail = detail.empty() ? std::string("{}") : std::string(detail);
  entry.recorded_at = now;
  entries_.push_back(entry);

  AuditAppendResult result;
  result.entry = std::move(entry);
  return result;
}

AuditExportResult export_audit(const ImmutableAuditLog& log, std::uint64_t from,
                               std::uint64_t to, std::uint64_t exported_at) {
  AuditExportResult result;
  if (from > to) {
    result.error = AuditError::range_reversed;
    return result;
  }

  std::string payload;
  for (const AuditEntry& entry : log.entries()) {
    if (entry.sequence < from || entry.sequence > to) continue;
    payload.append(entry_line(entry));
    ++result.export_.count;
  }

  result.export_.from = from;
  result.export_.to = to;
  result.export_.exported_at = exported_at;
  result.export_.sha256 = sha256_hex(payload);
  result.export_.payload = std::move(payload);
  return result;
}

}  // namespace poko::moderation
