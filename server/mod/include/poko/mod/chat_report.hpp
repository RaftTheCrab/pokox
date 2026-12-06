// GAME-07: in-game chat and reports (plan 02). A report is raised from a chat
// message and inherits that message's session, so a moderator always works a
// report inside the session it happened in. Chat is per-sender rate limited.
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace poko::moderation {

inline constexpr std::size_t kMaxChatLength = 240;
inline constexpr std::uint64_t kChatWindowSeconds = 10;
inline constexpr std::size_t kChatBurst = 5;

enum class ChatError : std::uint8_t {
  none,
  empty_body,
  too_long,
  control_char,
  rate_limited,
  unknown_message,
  empty_reporter,
  empty_reason,
  already_reported,
};

std::string_view name(ChatError error);

struct ChatMessage {
  std::string id;
  std::string session_id;
  std::string sender;
  std::string body;
  std::uint64_t sent_at = 0;
};

struct ChatAppendResult {
  ChatError error = ChatError::none;
  ChatMessage message;

  [[nodiscard]] bool ok() const { return error == ChatError::none; }
};

struct Report {
  std::string id;
  std::string message_id;
  std::string session_id;
  std::string reporter;
  std::string reason;
  std::uint64_t created_at = 0;
};

struct ReportResult {
  ChatError error = ChatError::none;
  Report report;

  [[nodiscard]] bool ok() const { return error == ChatError::none; }
};

class ChatLog {
 public:
  // Rejects an empty, oversized or control-character body and a sender who
  // has already used kChatBurst messages inside kChatWindowSeconds.
  ChatAppendResult append(std::string_view session_id, std::string_view sender,
                          std::string_view body, std::uint64_t now);

  // The report is bound to the message's session; the same message cannot be
  // reported twice by one player.
  ReportResult report(std::string_view message_id, std::string_view reporter,
                      std::string_view reason, std::uint64_t now);

  [[nodiscard]] const std::vector<ChatMessage>& messages() const {
    return messages_;
  }
  [[nodiscard]] const std::vector<Report>& reports() const { return reports_; }

 private:
  std::vector<ChatMessage> messages_;
  std::vector<Report> reports_;
  std::unordered_map<std::string, std::deque<std::uint64_t>> recent_;
  std::uint64_t next_message_ = 1;
  std::uint64_t next_report_ = 1;
};

}  // namespace poko::moderation
