#include "poko/ops/support_tickets.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "OPS-06 failed: " << message << '\n';
    std::exit(1);
  }
}
}  // namespace

int main() {
  using namespace poko::ops;
  static_assert(!kSupportCanTakeModAction, "support must never take mod actions");

  SupportDesk desk;
  const std::string body = "I cannot log in on my new phone.";

  check(desk.open("", "p-1", TicketCategory::account, TicketPriority::normal, "Login",
                  body, 100) == TicketError::empty_id,
        "empty id accepted");
  check(desk.open("t-1", "", TicketCategory::account, TicketPriority::normal, "Login",
                  body, 100) == TicketError::empty_player,
        "empty player accepted");
  check(desk.open("t-1", "p-1", TicketCategory::account, TicketPriority::normal, "",
                  body, 100) == TicketError::empty_subject,
        "empty subject accepted");
  check(desk.open("t-1", "p-1", TicketCategory::account, TicketPriority::normal,
                  std::string(kTicketSubjectMax + 1, 's'), body, 100) ==
            TicketError::subject_too_long,
        "long subject accepted");
  check(desk.open("t-1", "p-1", TicketCategory::account, TicketPriority::normal, "Login",
                  "", 100) == TicketError::empty_body,
        "empty body accepted");
  check(desk.open("t-1", "p-1", TicketCategory::account, TicketPriority::normal, "Login",
                  std::string(kTicketMessageMax + 1, 'b'), 100) == TicketError::body_too_long,
        "long body accepted");
  check(desk.size() == 0, "a refused ticket was stored");

  check(desk.open("t-1", "p-1", TicketCategory::account, TicketPriority::normal, "Login",
                  body, 100) == TicketError::none,
        "open refused");
  check(desk.open("t-1", "p-2", TicketCategory::other, TicketPriority::low, "Dup", body,
                  100) == TicketError::duplicate_id,
        "duplicate id accepted");
  const Ticket* t1 = desk.find("t-1");
  check(t1 && t1->state == TicketState::open && t1->thread.size() == 1 &&
            t1->thread[0].author == TicketAuthor::player,
        "opened ticket shape wrong");

  // Per-player open cap.
  for (std::size_t i = 2; i <= kOpenTicketsPerPlayer; ++i) {
    check(desk.open("t-" + std::to_string(i), "p-1", TicketCategory::other,
                    TicketPriority::low, "Sub", body, 100 + i) == TicketError::none,
          "ticket under cap refused");
  }
  check(desk.open("t-over", "p-1", TicketCategory::other, TicketPriority::low, "Sub", body,
                  200) == TicketError::too_many_open,
        "open cap not enforced");
  check(desk.open_count("p-1") == kOpenTicketsPerPlayer, "open count wrong");

  // Queue order: urgent first, then oldest.
  check(desk.open("t-u", "p-9", TicketCategory::purchase, TicketPriority::urgent, "Charged",
                  body, 500) == TicketError::none,
        "urgent open refused");
  const auto queue = desk.queue();
  check(queue.size() == kOpenTicketsPerPlayer + 1 && queue[0] == "t-u" && queue[1] == "t-1",
        "queue is not urgent-first then oldest");

  // SLA: normal ticket breaches at 72h without a public agent reply.
  check(desk.breached(100 + first_response_sla(TicketPriority::normal) - 1).size() == 0 ||
            desk.breached(100 + first_response_sla(TicketPriority::normal) - 1)[0] != "t-1",
        "t-1 breached before SLA");
  const auto breached = desk.breached(100 + first_response_sla(TicketPriority::normal));
  bool t1_breached = false;
  for (const auto& id : breached) t1_breached = t1_breached || id == "t-1";
  check(t1_breached, "t-1 did not breach at SLA");

  // Assign and reply. An internal note does not count as first response.
  check(desk.assign("nope", "a-1", 300) == TicketError::unknown_ticket, "unknown assigned");
  check(desk.assign("t-1", "", 300) == TicketError::empty_agent, "empty agent accepted");
  check(desk.assign("t-1", "a-1", 300) == TicketError::none, "assign refused");
  check(desk.find("t-1")->state == TicketState::assigned &&
            desk.find("t-1")->assigned_agent == "a-1",
        "assignment not recorded");
  check(desk.agent_reply("t-1", "a-1", "Looks like a device-binding issue.", true, 310) ==
            TicketError::none,
        "internal note refused");
  check(!desk.find("t-1")->first_agent_reply_at &&
            desk.find("t-1")->state == TicketState::assigned,
        "internal note counted as first response");
  check(desk.agent_reply("t-1", "a-1", "Please try the recovery code.", false, 320) ==
            TicketError::none,
        "public reply refused");
  check(desk.find("t-1")->first_agent_reply_at == 320 &&
            desk.find("t-1")->state == TicketState::waiting_on_player,
        "public reply did not stamp first response or move state");
  check(!desk.find("t-1")->sla_breached(1'000'000), "replied ticket still breaches");

  // Player view hides internal notes and system events.
  const auto view = desk.find("t-1")->player_view();
  check(view.size() == 2 && view[0].author == TicketAuthor::player &&
            view[1].author == TicketAuthor::agent && !view[1].internal_note,
        "player view leaks internal notes");
  check(desk.find("t-1")->thread.size() == 4, "thread is not append-only and complete");

  // Player reply returns the ticket to the agent.
  check(desk.player_reply("t-1", "p-2", "hi", 330) == TicketError::not_ticket_owner,
        "other player replied");
  check(desk.player_reply("t-1", "p-1", "That worked, thanks.", 330) == TicketError::none,
        "player reply refused");
  check(desk.find("t-1")->state == TicketState::assigned, "player reply did not reassign");

  // Case link is reference only.
  check(desk.link_case("t-1", "") == TicketError::empty_id, "empty case linked");
  check(desk.link_case("t-1", "case-77") == TicketError::none, "case link refused");
  check(desk.find("t-1")->linked_case_id == "case-77", "case link not stored");

  // Resolve, reopen inside window, resolve again, sweep closes after window.
  check(desk.close("t-1", 340) == TicketError::wrong_state, "closed before resolve");
  check(desk.resolve("t-1", "a-1", 340) == TicketError::none, "resolve refused");
  check(desk.find("t-1")->state == TicketState::resolved &&
            desk.find("t-1")->resolved_at == 340,
        "resolution not recorded");
  check(desk.open_count("p-1") == kOpenTicketsPerPlayer - 1, "resolved ticket still open");
  check(desk.agent_reply("t-1", "a-1", "x", false, 341) == TicketError::wrong_state,
        "agent replied to resolved ticket");
  check(desk.reopen("t-1", "p-2", "again", 350) == TicketError::not_ticket_owner,
        "other player reopened");
  check(desk.reopen("t-1", "p-1", "", 350) == TicketError::empty_body, "empty reopen");
  check(desk.reopen("t-1", "p-1", "It broke again.", 350) == TicketError::none,
        "reopen refused");
  check(desk.find("t-1")->state == TicketState::assigned &&
            desk.find("t-1")->reopen_count == 1 && !desk.find("t-1")->resolved_at,
        "reopen state wrong");
  check(desk.resolve("t-1", "a-1", 360) == TicketError::none, "second resolve refused");
  check(desk.reopen("t-1", "p-1", "late", 360 + kTicketReopenWindow + 1) ==
            TicketError::reopen_window_passed,
        "reopen after window accepted");
  const auto swept = desk.sweep(360 + kTicketReopenWindow + 1);
  check(swept.size() == 1 && swept[0] == "t-1", "sweep did not close t-1");
  check(desk.find("t-1")->state == TicketState::closed, "swept ticket not closed");
  check(desk.close("t-1", 999) == TicketError::wrong_state, "closed twice");
  check(desk.reopen("t-1", "p-1", "x", 999) == TicketError::wrong_state,
        "closed ticket reopened");
  check(desk.player_reply("t-1", "p-1", "x", 999) == TicketError::wrong_state,
        "closed ticket replied");

  // Manual close of a resolved ticket.
  check(desk.resolve("t-u", "a-2", 600) == TicketError::none, "urgent resolve refused");
  check(desk.close("t-u", 601) == TicketError::none, "manual close refused");
  check(desk.find("t-u")->closed_at == 601, "close time not recorded");

  check(first_response_sla(TicketPriority::urgent) < first_response_sla(TicketPriority::high) &&
            first_response_sla(TicketPriority::high) < first_response_sla(TicketPriority::normal) &&
            first_response_sla(TicketPriority::normal) < first_response_sla(TicketPriority::low),
        "SLA ladder is not monotonic");
  check(name(TicketState::waiting_on_player) == "waiting_on_player" &&
            name(TicketError::reopen_window_passed) == "reopen_window_passed" &&
            name(TicketCategory::report_abuse) == "report_abuse" &&
            name(TicketPriority::urgent) == "urgent",
        "enum names wrong");

  std::cout << "OPS-06 support tickets passed\n";
}
