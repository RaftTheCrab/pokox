// MOD-02: append-only moderation audit (spec 10). The log exposes append and
// read only: there is no update, erase or clear path, and the Postgres trigger
// migration rejects UPDATE/DELETE/TRUNCATE underneath. Export produces
// deterministic JSONL plus a SHA-256 so the daily blob can be verified against
// what the log held. Sequence numbers start at 1 and never repeat.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::moderation {

enum class AuditError : std::uint8_t {
  none,
  empty_actor,
  empty_action,
  empty_subject,
  clock_regressed,
  range_reversed,
};

std::string_view name(AuditError error);
std::string_view studio_explanation(AuditError error);

struct AuditEntry {
  std::uint64_t sequence = 0;
  std::string actor;
  std::string action;
  std::string subject;
  std::string detail;  // JSON text, '{}' when there is nothing to add
  std::uint64_t recorded_at = 0;
};

struct AuditAppendResult {
  AuditError error = AuditError::none;
  AuditEntry entry;

  [[nodiscard]] bool ok() const { return error == AuditError::none; }
};

class ImmutableAuditLog {
 public:
  // The server clock must never move backwards between appends.
  AuditAppendResult append(std::string_view actor, std::string_view action,
                           std::string_view subject, std::string_view detail,
                           std::uint64_t now);

  [[nodiscard]] const std::vector<AuditEntry>& entries() const { return entries_; }
  [[nodiscard]] std::size_t size() const { return entries_.size(); }

 private:
  std::vector<AuditEntry> entries_;
};

struct AuditExport {
  std::uint64_t from = 0;
  std::uint64_t to = 0;
  std::size_t count = 0;
  std::uint64_t exported_at = 0;
  std::string sha256;   // lowercase hex of payload
  std::string payload;  // one JSON object per entry, newline terminated
};

struct AuditExportResult {
  AuditError error = AuditError::none;
  AuditExport export_;

  [[nodiscard]] bool ok() const { return error == AuditError::none; }
};

// Inclusive sequence range. An empty range is a valid, empty export.
AuditExportResult export_audit(const ImmutableAuditLog& log, std::uint64_t from,
                               std::uint64_t to, std::uint64_t exported_at);

}  // namespace poko::moderation
