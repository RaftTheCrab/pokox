#include "poko/mod/chat_report.hpp"

namespace poko::moderation {

namespace {

// Strict UTF-8 per RFC 3629. Reject controls, lone continuation bytes,
// truncated sequences, overlong encodings, UTF-16 surrogates and code
// points above U+10FFFF before the message reaches JSONL audit output.
bool has_control_or_invalid_utf8(std::string_view text) {
  std::size_t i = 0;
  while (i < text.size()) {
    const auto lead = static_cast<unsigned char>(text[i]);
    if (lead < 0x20 || lead == 0x7f) return true;
    if (lead < 0x80) { ++i; continue; }

    std::size_t need = 0;
    std::uint32_t code_point = 0;
    std::uint32_t minimum = 0;
    if (lead >= 0xc2 && lead <= 0xdf) {
      need = 1; code_point = lead & 0x1fu; minimum = 0x80u;
    } else if (lead >= 0xe0 && lead <= 0xef) {
      need = 2; code_point = lead & 0x0fu; minimum = 0x800u;
    } else if (lead >= 0xf0 && lead <= 0xf4) {
      need = 3; code_point = lead & 0x07u; minimum = 0x10000u;
    } else {
      return true;
    }
    if (need > text.size() - i - 1) return true;
    for (std::size_t j = 1; j <= need; ++j) {
      const auto byte = static_cast<unsigned char>(text[i + j]);
      if ((byte & 0xc0u) != 0x80u) return true;
      code_point = (code_point << 6u) | (byte & 0x3fu);
    }
    if (code_point < minimum || (code_point >= 0xd800u && code_point <= 0xdfffu) ||
        code_point > 0x10ffffu) return true;
    i += need + 1;
  }
  return false;
}

}  // namespace

std::string_view name(ChatError error) {
  switch (error) {
    case ChatError::none: return "none";
    case ChatError::empty_body: return "empty_body";
    case ChatError::too_long: return "too_long";
    case ChatError::control_char: return "control_char";
    case ChatError::rate_limited: return "rate_limited";
    case ChatError::unknown_message: return "unknown_message";
    case ChatError::empty_reporter: return "empty_reporter";
    case ChatError::empty_reason: return "empty_reason";
    case ChatError::already_reported: return "already_reported";
  }
  return "unknown";
}

ChatAppendResult ChatLog::append(std::string_view session_id, std::string_view sender,
                                 std::string_view body, std::uint64_t now) {
  ChatAppendResult result;
  if (body.empty()) { result.error = ChatError::empty_body; return result; }
  if (body.size() > kMaxChatLength) { result.error = ChatError::too_long; return result; }
  if (has_control_or_invalid_utf8(body)) { result.error = ChatError::control_char; return result; }

  std::deque<std::uint64_t>& recent = recent_[std::string(sender)];
  while (!recent.empty() && now >= recent.front() + kChatWindowSeconds) recent.pop_front();
  if (recent.size() >= kChatBurst) { result.error = ChatError::rate_limited; return result; }
  recent.push_back(now);

  ChatMessage message;
  message.id = "m" + std::to_string(next_message_++);
  message.session_id = std::string(session_id);
  message.sender = std::string(sender);
  message.body = std::string(body);
  message.sent_at = now;
  messages_.push_back(message);
  result.message = message;
  return result;
}

ReportResult ChatLog::report(std::string_view message_id, std::string_view reporter,
                             std::string_view reason, std::uint64_t now) {
  ReportResult result;
  if (reporter.empty()) { result.error = ChatError::empty_reporter; return result; }
  if (reason.empty()) { result.error = ChatError::empty_reason; return result; }

  const ChatMessage* found = nullptr;
  for (const ChatMessage& message : messages_) {
    if (message.id == message_id) { found = &message; break; }
  }
  if (found == nullptr) { result.error = ChatError::unknown_message; return result; }
  for (const Report& report : reports_) {
    if (report.message_id == message_id && report.reporter == reporter) {
      result.error = ChatError::already_reported;
      return result;
    }
  }

  Report report;
  report.id = "r" + std::to_string(next_report_++);
  report.message_id = found->id;
  report.session_id = found->session_id;
  report.reporter = std::string(reporter);
  report.reason = std::string(reason);
  report.created_at = now;
  reports_.push_back(report);
  result.report = report;
  return result;
}

}  // namespace poko::moderation
