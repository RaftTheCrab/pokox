// OPS-07: Poko Bot (plan 02, "ADD Poko Bot").
//
// The community bot's transport-agnostic core: parse a chat command, check
// the caller's tier and rate budget, route to a registered handler, and queue
// outbound announcements for subscribed channels. Discord, Telegram or any
// other adapter sits above this header and only moves strings.
//
// The bot is read-only toward the platform. It cannot take a moderation
// action, move Pokoins or name a moderator. Those are constants, not settings.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::ops {

inline constexpr bool kBotCanTakeModAction = false;
inline constexpr bool kBotCanMovePokoins = false;
inline constexpr bool kBotRevealsModeratorIdentity = false;

inline constexpr char kBotPrefix = '!';
inline constexpr std::size_t kBotCommandNameMax = 32;
inline constexpr std::size_t kBotArgsMax = 8;
inline constexpr std::size_t kBotReplyMax = 1'800;  // under common chat limits
inline constexpr std::uint32_t kBotCommandsPerMinute = 10;
inline constexpr std::uint64_t kBotCooldown = 30;  // seconds after a burst
inline constexpr std::size_t kBotOutboxMax = 500;

enum class BotTier : std::uint8_t { everyone, channel_owner, ops };

enum class AnnouncementKind : std::uint8_t {
  news,            // OPS-05 published post
  seasonal_event,  // OPS-04 event start or end
  release,         // VER-09 tagged release
  status,          // service status change
};

enum class BotError : std::uint8_t {
  none,
  not_a_command,
  empty_command,
  command_too_long,
  too_many_args,
  unknown_command,
  forbidden,
  rate_limited,
  duplicate_command,
  invalid_name,
  handler_missing,
  empty_channel,
  not_subscribed,
  duplicate_announcement,
  outbox_full,
  reply_too_long,
};

[[nodiscard]] inline std::string_view name(BotTier tier) {
  switch (tier) {
    case BotTier::everyone: return "everyone";
    case BotTier::channel_owner: return "channel_owner";
    case BotTier::ops: return "ops";
  }
  return "unknown";
}

[[nodiscard]] inline std::string_view name(AnnouncementKind kind) {
  switch (kind) {
    case AnnouncementKind::news: return "news";
    case AnnouncementKind::seasonal_event: return "seasonal_event";
    case AnnouncementKind::release: return "release";
    case AnnouncementKind::status: return "status";
  }
  return "unknown";
}

[[nodiscard]] inline std::string_view name(BotError error) {
  switch (error) {
    case BotError::none: return "none";
    case BotError::not_a_command: return "not_a_command";
    case BotError::empty_command: return "empty_command";
    case BotError::command_too_long: return "command_too_long";
    case BotError::too_many_args: return "too_many_args";
    case BotError::unknown_command: return "unknown_command";
    case BotError::forbidden: return "forbidden";
    case BotError::rate_limited: return "rate_limited";
    case BotError::duplicate_command: return "duplicate_command";
    case BotError::invalid_name: return "invalid_name";
    case BotError::handler_missing: return "handler_missing";
    case BotError::empty_channel: return "empty_channel";
    case BotError::not_subscribed: return "not_subscribed";
    case BotError::duplicate_announcement: return "duplicate_announcement";
    case BotError::outbox_full: return "outbox_full";
    case BotError::reply_too_long: return "reply_too_long";
  }
  return "unknown";
}

struct ParsedCommand {
  std::string name;  // lower-case, without prefix
  std::vector<std::string> args;
};

// "!games top 5" -> {"games", {"top", "5"}}. Whitespace-separated; no quoting.
[[nodiscard]] inline BotError parse_command(std::string_view text, ParsedCommand& out) {
  out = ParsedCommand{};
  std::size_t i = 0;
  while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
  if (i >= text.size() || text[i] != kBotPrefix) return BotError::not_a_command;
  ++i;
  std::vector<std::string> tokens;
  std::string current;
  for (; i < text.size(); ++i) {
    const char ch = text[i];
    if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
      if (!current.empty()) tokens.push_back(std::move(current)), current.clear();
    } else {
      current.push_back(ch);
    }
  }
  if (!current.empty()) tokens.push_back(std::move(current));
  if (tokens.empty()) return BotError::empty_command;
  if (tokens[0].size() > kBotCommandNameMax) return BotError::command_too_long;
  if (tokens.size() - 1 > kBotArgsMax) return BotError::too_many_args;
  out.name = std::move(tokens[0]);
  for (char& ch : out.name) {
    if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
  }
  out.args.assign(std::make_move_iterator(tokens.begin() + 1),
                  std::make_move_iterator(tokens.end()));
  return BotError::none;
}

[[nodiscard]] inline bool valid_command_name(std::string_view name) {
  if (name.empty() || name.size() > kBotCommandNameMax) return false;
  for (char ch : name) {
    const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-';
    if (!ok) return false;
  }
  return true;
}

struct BotRequest {
  std::string channel_id;
  std::string user_id;
  BotTier tier = BotTier::everyone;
  std::vector<std::string> args;
  std::uint64_t now = 0;
};

using BotHandler = std::function<std::string(const BotRequest&)>;

struct BotCommand {
  std::string name;
  std::string help;
  BotTier min_tier = BotTier::everyone;
  BotHandler handler;
};

struct BotReply {
  BotError error = BotError::none;
  std::string text;
};

struct Announcement {
  AnnouncementKind kind = AnnouncementKind::news;
  std::string source_id;  // slug, event id, release tag or incident id
  std::string channel_id;
  std::string text;
  std::uint64_t queued_at = 0;
};

class PokoBot {
 public:
  BotError register_command(BotCommand command) {
    if (!valid_command_name(command.name)) return BotError::invalid_name;
    if (!command.handler) return BotError::handler_missing;
    if (commands_.count(command.name) != 0) return BotError::duplicate_command;
    const std::string key = command.name;
    commands_.emplace(key, std::move(command));
    return BotError::none;
  }

  [[nodiscard]] std::vector<std::string> command_names(BotTier tier) const {
    std::vector<std::string> names;
    for (const auto& entry : commands_) {
      if (static_cast<int>(entry.second.min_tier) <= static_cast<int>(tier)) {
        names.push_back(entry.first);
      }
    }
    return names;  // sorted by std::map
  }

  // Full pipeline: parse, rate-limit, authorise, dispatch, bound the reply.
  // Non-commands return not_a_command with no side effects so adapters can
  // pass every message through.
  BotReply handle(std::string_view channel_id, std::string_view user_id, BotTier tier,
                  std::string_view text, std::uint64_t now) {
    ParsedCommand parsed;
    const BotError parse = parse_command(text, parsed);
    if (parse != BotError::none) return {parse, {}};

    if (!consume_budget(user_id, now)) return {BotError::rate_limited, {}};

    const auto it = commands_.find(parsed.name);
    if (it == commands_.end()) return {BotError::unknown_command, {}};
    if (static_cast<int>(tier) < static_cast<int>(it->second.min_tier)) {
      return {BotError::forbidden, {}};
    }

    BotRequest request;
    request.channel_id.assign(channel_id);
    request.user_id.assign(user_id);
    request.tier = tier;
    request.args = std::move(parsed.args);
    request.now = now;
    std::string reply = it->second.handler(request);
    if (reply.size() > kBotReplyMax) return {BotError::reply_too_long, {}};
    return {BotError::none, std::move(reply)};
  }

  // Subscriptions are per channel and kind; nothing is announced anywhere
  // that did not opt in.
  BotError subscribe(std::string_view channel_id, AnnouncementKind kind) {
    if (channel_id.empty()) return BotError::empty_channel;
    subscriptions_[std::string(channel_id)].insert(kind);
    return BotError::none;
  }

  BotError unsubscribe(std::string_view channel_id, AnnouncementKind kind) {
    const auto it = subscriptions_.find(std::string(channel_id));
    if (it == subscriptions_.end() || it->second.erase(kind) == 0) {
      return BotError::not_subscribed;
    }
    if (it->second.empty()) subscriptions_.erase(it);
    return BotError::none;
  }

  [[nodiscard]] bool subscribed(std::string_view channel_id, AnnouncementKind kind) const {
    const auto it = subscriptions_.find(std::string(channel_id));
    return it != subscriptions_.end() && it->second.count(kind) != 0;
  }

  // Queues one message per subscribed channel. The (kind, source_id) pair is
  // announced once ever, so a replayed feed cannot repost. Returns the number
  // of channels queued, or an error when nothing was queued.
  std::pair<BotError, std::size_t> announce(AnnouncementKind kind, std::string_view source_id,
                                            std::string_view text, std::uint64_t now) {
    if (text.size() > kBotReplyMax) return {BotError::reply_too_long, 0};
    const std::string key = std::string(name(kind)) + ":" + std::string(source_id);
    if (announced_.count(key) != 0) return {BotError::duplicate_announcement, 0};

    std::vector<std::string> targets;
    for (const auto& entry : subscriptions_) {
      if (entry.second.count(kind) != 0) targets.push_back(entry.first);
    }
    if (outbox_.size() + targets.size() > kBotOutboxMax) return {BotError::outbox_full, 0};

    announced_.insert(key);
    for (const std::string& channel : targets) {
      Announcement a;
      a.kind = kind;
      a.source_id.assign(source_id);
      a.channel_id = channel;
      a.text.assign(text);
      a.queued_at = now;
      outbox_.push_back(std::move(a));
    }
    return {BotError::none, targets.size()};
  }

  // Adapters drain in order. Delivery failures are the adapter's concern; the
  // core does not retry because retries are where duplicate posts come from.
  [[nodiscard]] std::optional<Announcement> pop_outbox() {
    if (outbox_.empty()) return std::nullopt;
    Announcement a = std::move(outbox_.front());
    outbox_.pop_front();
    return a;
  }

  [[nodiscard]] std::size_t outbox_size() const { return outbox_.size(); }
  [[nodiscard]] std::size_t command_count() const { return commands_.size(); }

  [[nodiscard]] std::uint32_t remaining_budget(std::string_view user_id,
                                               std::uint64_t now) const {
    const auto it = budgets_.find(std::string(user_id));
    if (it == budgets_.end()) return kBotCommandsPerMinute;
    const Budget& b = it->second;
    if (b.cooldown_until && now < *b.cooldown_until) return 0;
    std::uint32_t used = 0;
    for (std::uint64_t at : b.recent) {
      if (at + 60 > now) ++used;
    }
    return used >= kBotCommandsPerMinute ? 0 : kBotCommandsPerMinute - used;
  }

 private:
  struct Budget {
    std::deque<std::uint64_t> recent;
    std::optional<std::uint64_t> cooldown_until;
  };

  bool consume_budget(std::string_view user_id, std::uint64_t now) {
    Budget& b = budgets_[std::string(user_id)];
    if (b.cooldown_until) {
      if (now < *b.cooldown_until) return false;
      b.cooldown_until.reset();
      b.recent.clear();
    }
    while (!b.recent.empty() && b.recent.front() + 60 <= now) b.recent.pop_front();
    if (b.recent.size() >= kBotCommandsPerMinute) {
      b.cooldown_until = now + kBotCooldown;
      return false;
    }
    b.recent.push_back(now);
    return true;
  }

  std::map<std::string, BotCommand> commands_;
  std::map<std::string, std::set<AnnouncementKind>> subscriptions_;
  std::set<std::string> announced_;
  std::deque<Announcement> outbox_;
  std::map<std::string, Budget> budgets_;
};

}  // namespace poko::ops
