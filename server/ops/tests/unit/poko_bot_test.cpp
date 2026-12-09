#include "poko/ops/poko_bot.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "OPS-07 failed: " << message << '\n';
    std::exit(1);
  }
}
}  // namespace

int main() {
  using namespace poko::ops;
  static_assert(!kBotCanTakeModAction, "bot must never take mod actions");
  static_assert(!kBotCanMovePokoins, "bot must never move Pokoins");
  static_assert(!kBotRevealsModeratorIdentity, "bot must never name a moderator");

  // Parser.
  ParsedCommand parsed;
  check(parse_command("hello there", parsed) == BotError::not_a_command, "plain text parsed");
  check(parse_command("", parsed) == BotError::not_a_command, "empty text parsed");
  check(parse_command("!", parsed) == BotError::empty_command, "bare prefix accepted");
  check(parse_command("!   ", parsed) == BotError::empty_command, "blank command accepted");
  check(parse_command("!" + std::string(kBotCommandNameMax + 1, 'a'), parsed) ==
            BotError::command_too_long,
        "long command name accepted");
  check(parse_command("!x 1 2 3 4 5 6 7 8 9", parsed) == BotError::too_many_args,
        "too many args accepted");
  check(parse_command("  !Games  top\t5 ", parsed) == BotError::none, "valid command refused");
  check(parsed.name == "games" && parsed.args.size() == 2 && parsed.args[0] == "top" &&
            parsed.args[1] == "5",
        "parse result wrong");

  check(valid_command_name("ping") && valid_command_name("top-games"),
        "valid names refused");
  check(!valid_command_name("") && !valid_command_name("Ping") &&
            !valid_command_name("ping!") && !valid_command_name("a b"),
        "invalid names accepted");

  // Registry.
  PokoBot bot;
  BotCommand ping;
  ping.name = "ping";
  ping.help = "Liveness check.";
  ping.handler = [](const BotRequest&) { return std::string("pong"); };
  BotCommand bad = ping;
  bad.name = "Ping";
  check(bot.register_command(bad) == BotError::invalid_name, "invalid name registered");
  bad = ping;
  bad.handler = nullptr;
  check(bot.register_command(bad) == BotError::handler_missing, "null handler registered");
  check(bot.register_command(ping) == BotError::none, "ping refused");
  check(bot.register_command(ping) == BotError::duplicate_command, "duplicate registered");

  BotCommand echo;
  echo.name = "echo";
  echo.handler = [](const BotRequest& r) {
    std::string out;
    for (const auto& a : r.args) out += a + "|";
    return out;
  };
  BotCommand huge;
  huge.name = "huge";
  huge.handler = [](const BotRequest&) { return std::string(kBotReplyMax + 1, 'x'); };
  BotCommand subscribe_cmd;
  subscribe_cmd.name = "subscribe";
  subscribe_cmd.min_tier = BotTier::channel_owner;
  subscribe_cmd.handler = [](const BotRequest& r) { return "subscribed " + r.channel_id; };
  BotCommand status_cmd;
  status_cmd.name = "status-post";
  status_cmd.min_tier = BotTier::ops;
  status_cmd.handler = [](const BotRequest&) { return std::string("posted"); };
  check(bot.register_command(echo) == BotError::none && bot.register_command(huge) == BotError::none &&
            bot.register_command(subscribe_cmd) == BotError::none &&
            bot.register_command(status_cmd) == BotError::none,
        "command set refused");
  check(bot.command_count() == 5, "command count wrong");
  check(bot.command_names(BotTier::everyone).size() == 3 &&
            bot.command_names(BotTier::channel_owner).size() == 4 &&
            bot.command_names(BotTier::ops).size() == 5,
        "tiered command listing wrong");

  // Dispatch.
  BotReply r = bot.handle("ch-1", "u-1", BotTier::everyone, "gm everyone", 100);
  check(r.error == BotError::not_a_command, "chat message dispatched");
  check(bot.remaining_budget("u-1", 100) == kBotCommandsPerMinute,
        "non-command consumed budget");
  r = bot.handle("ch-1", "u-1", BotTier::everyone, "!ping", 100);
  check(r.error == BotError::none && r.text == "pong", "ping failed");
  r = bot.handle("ch-1", "u-1", BotTier::everyone, "!ECHO a b", 101);
  check(r.error == BotError::none && r.text == "a|b|", "echo failed or not case-folded");
  r = bot.handle("ch-1", "u-1", BotTier::everyone, "!nope", 102);
  check(r.error == BotError::unknown_command, "unknown command dispatched");
  r = bot.handle("ch-1", "u-1", BotTier::everyone, "!subscribe news", 103);
  check(r.error == BotError::forbidden && r.text.empty(), "everyone ran an owner command");
  r = bot.handle("ch-1", "u-1", BotTier::channel_owner, "!status-post up", 104);
  check(r.error == BotError::forbidden, "owner ran an ops command");
  r = bot.handle("ch-1", "owner", BotTier::channel_owner, "!subscribe news", 104);
  check(r.error == BotError::none && r.text == "subscribed ch-1", "owner command failed");
  r = bot.handle("ch-1", "ops", BotTier::ops, "!status-post up", 104);
  check(r.error == BotError::none && r.text == "posted", "ops command failed");
  r = bot.handle("ch-1", "u-1", BotTier::everyone, "!huge", 105);
  check(r.error == BotError::reply_too_long && r.text.empty(), "oversized reply passed");

  // Rate limit: u-1 has used 5 of 10 (ping, echo, nope, subscribe, status-post, huge = 6).
  check(bot.remaining_budget("u-1", 105) == kBotCommandsPerMinute - 6, "budget count wrong");
  for (std::uint32_t i = 0; i < kBotCommandsPerMinute - 6; ++i) {
    check(bot.handle("ch-1", "u-1", BotTier::everyone, "!ping", 106).error == BotError::none,
          "command under budget refused");
  }
  check(bot.remaining_budget("u-1", 106) == 0, "budget not exhausted");
  r = bot.handle("ch-1", "u-1", BotTier::everyone, "!ping", 107);
  check(r.error == BotError::rate_limited, "burst not limited");
  check(bot.handle("ch-1", "u-1", BotTier::everyone, "!ping", 107 + kBotCooldown - 1).error ==
            BotError::rate_limited,
        "cooldown not enforced");
  check(bot.handle("ch-1", "u-2", BotTier::everyone, "!ping", 107).error == BotError::none,
        "another user was limited");
  check(bot.handle("ch-1", "u-1", BotTier::everyone, "!ping", 107 + kBotCooldown).error ==
            BotError::none,
        "cooldown did not lift");
  check(bot.remaining_budget("u-1", 107 + kBotCooldown) == kBotCommandsPerMinute - 1,
        "budget did not reset after cooldown");

  // Subscriptions and announcements.
  check(bot.subscribe("", AnnouncementKind::news) == BotError::empty_channel,
        "empty channel subscribed");
  check(bot.unsubscribe("ch-1", AnnouncementKind::news) == BotError::not_subscribed,
        "unsubscribed an absent subscription");
  check(bot.subscribe("ch-1", AnnouncementKind::news) == BotError::none, "subscribe refused");
  check(bot.subscribe("ch-1", AnnouncementKind::news) == BotError::none,
        "re-subscribe is not idempotent");
  check(bot.subscribe("ch-2", AnnouncementKind::news) == BotError::none, "ch-2 refused");
  check(bot.subscribe("ch-2", AnnouncementKind::release) == BotError::none,
        "ch-2 release refused");
  check(bot.subscribed("ch-1", AnnouncementKind::news) &&
            !bot.subscribed("ch-1", AnnouncementKind::release),
        "subscription lookup wrong");

  auto result = bot.announce(AnnouncementKind::news, "launch", "Launch day is here.", 200);
  check(result.first == BotError::none && result.second == 2, "news not fanned out to 2");
  check(bot.outbox_size() == 2, "outbox size wrong");
  result = bot.announce(AnnouncementKind::news, "launch", "Launch day is here.", 201);
  check(result.first == BotError::duplicate_announcement && result.second == 0,
        "replayed announcement queued again");
  check(bot.outbox_size() == 2, "duplicate grew the outbox");
  result = bot.announce(AnnouncementKind::release, "launch", "Tag launch", 202);
  check(result.first == BotError::none && result.second == 1,
        "same id under another kind was treated as a duplicate");
  result = bot.announce(AnnouncementKind::seasonal_event, "winter", "Winter begins.", 203);
  check(result.first == BotError::none && result.second == 0,
        "announcement with no subscribers errored or queued");
  result = bot.announce(AnnouncementKind::seasonal_event, "winter", "Winter begins.", 204);
  check(result.first == BotError::duplicate_announcement,
        "zero-subscriber announcement was not recorded as announced");
  result = bot.announce(AnnouncementKind::status, "inc-1", std::string(kBotReplyMax + 1, 's'),
                        205);
  check(result.first == BotError::reply_too_long, "oversized announcement accepted");

  auto first = bot.pop_outbox();
  check(first && first->channel_id == "ch-1" && first->kind == AnnouncementKind::news &&
            first->source_id == "launch" && first->queued_at == 200,
        "first outbox item wrong");
  auto second = bot.pop_outbox();
  check(second && second->channel_id == "ch-2" && second->kind == AnnouncementKind::news,
        "second outbox item wrong");
  auto third = bot.pop_outbox();
  check(third && third->channel_id == "ch-2" && third->kind == AnnouncementKind::release,
        "third outbox item wrong");
  check(!bot.pop_outbox() && bot.outbox_size() == 0, "outbox not drained");

  check(bot.unsubscribe("ch-2", AnnouncementKind::news) == BotError::none, "unsubscribe refused");
  check(!bot.subscribed("ch-2", AnnouncementKind::news) &&
            bot.subscribed("ch-2", AnnouncementKind::release),
        "unsubscribe removed the wrong kind");
  result = bot.announce(AnnouncementKind::news, "patch", "Patch notes.", 300);
  check(result.first == BotError::none && result.second == 1, "unsubscribed channel still queued");
  (void)bot.pop_outbox();

  // Outbox cap.
  for (std::size_t i = 0; i < kBotOutboxMax; ++i) {
    check(bot.subscribe("fan-" + std::to_string(i), AnnouncementKind::status) == BotError::none,
          "fan-out subscribe refused");
  }
  result = bot.announce(AnnouncementKind::status, "inc-2", "Degraded.", 400);
  check(result.first == BotError::none && result.second == kBotOutboxMax,
        "fan-out to cap refused");
  result = bot.announce(AnnouncementKind::status, "inc-3", "Recovered.", 401);
  check(result.first == BotError::outbox_full && result.second == 0, "outbox overflowed");
  result = bot.announce(AnnouncementKind::status, "inc-3", "Recovered.", 402);
  check(result.first == BotError::outbox_full,
        "a refused announcement was recorded as announced");

  check(name(BotTier::channel_owner) == "channel_owner" &&
            name(AnnouncementKind::seasonal_event) == "seasonal_event" &&
            name(BotError::outbox_full) == "outbox_full",
        "enum names wrong");

  std::cout << "OPS-07 Poko Bot command and announcement core passed\n";
}
