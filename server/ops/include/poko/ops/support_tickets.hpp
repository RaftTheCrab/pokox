// OPS-06: player support tickets (plan 02, "ADD support tickets").
// Tickets move open -> assigned -> waiting_on_player -> resolved -> closed.
// A resolved ticket may be reopened by the player inside the reopen window.
// Every message is appended, never edited; internal notes are kept on the
// thread for audit but filtered from the player-facing view.
//
// Support is not moderation. A ticket may reference a moderation case id so
// an agent can point a player at the appeal flow, but nothing here can take
// a punitive action, vote on a case or move a ledger row.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::ops {

inline constexpr bool kSupportCanTakeModAction = false;
inline constexpr std::size_t kTicketSubjectMax = 140;
inline constexpr std::size_t kTicketMessageMax = 8'000;
inline constexpr std::size_t kOpenTicketsPerPlayer = 5;
inline constexpr std::uint64_t kTicketReopenWindow = 14ull * 24ull * 60ull * 60ull;

enum class TicketCategory : std::uint8_t {
  account,
  purchase,
  technical,
  report_abuse,  // routed to moderation by reference, not handled here
  other,
};

enum class TicketPriority : std::uint8_t { low, normal, high, urgent };

enum class TicketState : std::uint8_t {
  open,
  assigned,
  waiting_on_player,
  resolved,
  closed,
};

enum class TicketAuthor : std::uint8_t { player, agent, system };

[[nodiscard]] inline std::string_view name(TicketCategory category) {
  switch (category) {
    case TicketCategory::account: return "account";
    case TicketCategory::purchase: return "purchase";
    case TicketCategory::technical: return "technical";
    case TicketCategory::report_abuse: return "report_abuse";
    case TicketCategory::other: return "other";
  }
  return "unknown";
}

[[nodiscard]] inline std::string_view name(TicketPriority priority) {
  switch (priority) {
    case TicketPriority::low: return "low";
    case TicketPriority::normal: return "normal";
    case TicketPriority::high: return "high";
    case TicketPriority::urgent: return "urgent";
  }
  return "unknown";
}

[[nodiscard]] inline std::string_view name(TicketState state) {
  switch (state) {
    case TicketState::open: return "open";
    case TicketState::assigned: return "assigned";
    case TicketState::waiting_on_player: return "waiting_on_player";
    case TicketState::resolved: return "resolved";
    case TicketState::closed: return "closed";
  }
  return "unknown";
}

// First-response SLA in seconds, by priority. Assumed values: the plan names
// the feature only.
[[nodiscard]] inline constexpr std::uint64_t first_response_sla(TicketPriority p) {
  switch (p) {
    case TicketPriority::urgent: return 4ull * 60ull * 60ull;
    case TicketPriority::high: return 24ull * 60ull * 60ull;
    case TicketPriority::normal: return 72ull * 60ull * 60ull;
    case TicketPriority::low: return 7ull * 24ull * 60ull * 60ull;
  }
  return 72ull * 60ull * 60ull;
}

struct TicketMessage {
  TicketAuthor author = TicketAuthor::player;
  std::string author_id;
  std::string body;
  std::uint64_t at = 0;
  bool internal_note = false;  // agent-only; never in the player view
};

struct Ticket {
  std::string id;
  std::string player_id;
  TicketCategory category = TicketCategory::other;
  TicketPriority priority = TicketPriority::normal;
  TicketState state = TicketState::open;
  std::string subject;
  std::optional<std::string> assigned_agent;
  std::optional<std::string> linked_case_id;  // moderation case, reference only
  std::vector<TicketMessage> thread;
  std::uint64_t opened_at = 0;
  std::optional<std::uint64_t> first_agent_reply_at;
  std::optional<std::uint64_t> resolved_at;
  std::optional<std::uint64_t> closed_at;
  std::uint32_t reopen_count = 0;

  [[nodiscard]] std::vector<TicketMessage> player_view() const {
    std::vector<TicketMessage> visible;
    for (const TicketMessage& m : thread) {
      if (!m.internal_note) visible.push_back(m);
    }
    return visible;
  }

  [[nodiscard]] bool is_open() const {
    return state != TicketState::resolved && state != TicketState::closed;
  }

  // True when no agent has replied and the SLA has elapsed.
  [[nodiscard]] bool sla_breached(std::uint64_t now) const {
    if (first_agent_reply_at) return false;
    if (!is_open()) return false;
    return now >= opened_at + first_response_sla(priority);
  }
};

enum class TicketError : std::uint8_t {
  none,
  empty_id,
  empty_player,
  empty_subject,
  subject_too_long,
  empty_body,
  body_too_long,
  duplicate_id,
  unknown_ticket,
  wrong_state,
  too_many_open,
  empty_agent,
  not_ticket_owner,
  reopen_window_passed,
  internal_note_by_player,
};

[[nodiscard]] inline std::string_view name(TicketError error) {
  switch (error) {
    case TicketError::none: return "none";
    case TicketError::empty_id: return "empty_id";
    case TicketError::empty_player: return "empty_player";
    case TicketError::empty_subject: return "empty_subject";
    case TicketError::subject_too_long: return "subject_too_long";
    case TicketError::empty_body: return "empty_body";
    case TicketError::body_too_long: return "body_too_long";
    case TicketError::duplicate_id: return "duplicate_id";
    case TicketError::unknown_ticket: return "unknown_ticket";
    case TicketError::wrong_state: return "wrong_state";
    case TicketError::too_many_open: return "too_many_open";
    case TicketError::empty_agent: return "empty_agent";
    case TicketError::not_ticket_owner: return "not_ticket_owner";
    case TicketError::reopen_window_passed: return "reopen_window_passed";
    case TicketError::internal_note_by_player: return "internal_note_by_player";
  }
  return "unknown";
}

class SupportDesk {
 public:
  TicketError open(std::string_view id, std::string_view player_id,
                   TicketCategory category, TicketPriority priority,
                   std::string_view subject, std::string_view body,
                   std::uint64_t now) {
    if (id.empty()) return TicketError::empty_id;
    if (player_id.empty()) return TicketError::empty_player;
    if (subject.empty()) return TicketError::empty_subject;
    if (subject.size() > kTicketSubjectMax) return TicketError::subject_too_long;
    if (body.empty()) return TicketError::empty_body;
    if (body.size() > kTicketMessageMax) return TicketError::body_too_long;
    if (tickets_.count(std::string(id)) != 0) return TicketError::duplicate_id;
    if (open_count(player_id) >= kOpenTicketsPerPlayer) return TicketError::too_many_open;

    Ticket t;
    t.id.assign(id);
    t.player_id.assign(player_id);
    t.category = category;
    t.priority = priority;
    t.subject.assign(subject);
    t.opened_at = now;
    TicketMessage first;
    first.author = TicketAuthor::player;
    first.author_id = t.player_id;
    first.body.assign(body);
    first.at = now;
    t.thread.push_back(std::move(first));
    tickets_.emplace(t.id, std::move(t));
    return TicketError::none;
  }

  TicketError assign(std::string_view id, std::string_view agent_id, std::uint64_t now) {
    Ticket* t = find_mut(id);
    if (t == nullptr) return TicketError::unknown_ticket;
    if (agent_id.empty()) return TicketError::empty_agent;
    if (!t->is_open()) return TicketError::wrong_state;
    t->assigned_agent = std::string(agent_id);
    if (t->state == TicketState::open) t->state = TicketState::assigned;
    append_system(*t, "assigned", now);
    return TicketError::none;
  }

  // Agent reply. Public replies move the ticket to waiting_on_player and
  // stamp the first-response time; internal notes change neither.
  TicketError agent_reply(std::string_view id, std::string_view agent_id,
                          std::string_view body, bool internal_note,
                          std::uint64_t now) {
    Ticket* t = find_mut(id);
    if (t == nullptr) return TicketError::unknown_ticket;
    if (agent_id.empty()) return TicketError::empty_agent;
    if (body.empty()) return TicketError::empty_body;
    if (body.size() > kTicketMessageMax) return TicketError::body_too_long;
    if (!t->is_open()) return TicketError::wrong_state;
    TicketMessage m;
    m.author = TicketAuthor::agent;
    m.author_id.assign(agent_id);
    m.body.assign(body);
    m.at = now;
    m.internal_note = internal_note;
    t->thread.push_back(std::move(m));
    if (!internal_note) {
      if (!t->first_agent_reply_at) t->first_agent_reply_at = now;
      t->state = TicketState::waiting_on_player;
    }
    return TicketError::none;
  }

  TicketError player_reply(std::string_view id, std::string_view player_id,
                           std::string_view body, std::uint64_t now) {
    Ticket* t = find_mut(id);
    if (t == nullptr) return TicketError::unknown_ticket;
    if (t->player_id != player_id) return TicketError::not_ticket_owner;
    if (body.empty()) return TicketError::empty_body;
    if (body.size() > kTicketMessageMax) return TicketError::body_too_long;
    if (!t->is_open()) return TicketError::wrong_state;
    TicketMessage m;
    m.author = TicketAuthor::player;
    m.author_id.assign(player_id);
    m.body.assign(body);
    m.at = now;
    t->thread.push_back(std::move(m));
    t->state = t->assigned_agent ? TicketState::assigned : TicketState::open;
    return TicketError::none;
  }

  // Reference only: lets an agent point the player at the appeal flow.
  TicketError link_case(std::string_view id, std::string_view case_id) {
    Ticket* t = find_mut(id);
    if (t == nullptr) return TicketError::unknown_ticket;
    if (case_id.empty()) return TicketError::empty_id;
    t->linked_case_id = std::string(case_id);
    return TicketError::none;
  }

  TicketError resolve(std::string_view id, std::string_view agent_id, std::uint64_t now) {
    Ticket* t = find_mut(id);
    if (t == nullptr) return TicketError::unknown_ticket;
    if (agent_id.empty()) return TicketError::empty_agent;
    if (!t->is_open()) return TicketError::wrong_state;
    t->state = TicketState::resolved;
    t->resolved_at = now;
    append_system(*t, "resolved", now);
    return TicketError::none;
  }

  // Player may reopen a resolved ticket inside the window; closed is final.
  TicketError reopen(std::string_view id, std::string_view player_id,
                     std::string_view body, std::uint64_t now) {
    Ticket* t = find_mut(id);
    if (t == nullptr) return TicketError::unknown_ticket;
    if (t->player_id != player_id) return TicketError::not_ticket_owner;
    if (t->state != TicketState::resolved) return TicketError::wrong_state;
    if (body.empty()) return TicketError::empty_body;
    if (body.size() > kTicketMessageMax) return TicketError::body_too_long;
    if (!t->resolved_at || now > *t->resolved_at + kTicketReopenWindow) {
      return TicketError::reopen_window_passed;
    }
    if (open_count(player_id) >= kOpenTicketsPerPlayer) return TicketError::too_many_open;
    TicketMessage m;
    m.author = TicketAuthor::player;
    m.author_id.assign(player_id);
    m.body.assign(body);
    m.at = now;
    t->thread.push_back(std::move(m));
    t->state = t->assigned_agent ? TicketState::assigned : TicketState::open;
    t->resolved_at.reset();
    t->reopen_count += 1;
    append_system(*t, "reopened", now);
    return TicketError::none;
  }

  TicketError close(std::string_view id, std::uint64_t now) {
    Ticket* t = find_mut(id);
    if (t == nullptr) return TicketError::unknown_ticket;
    if (t->state == TicketState::closed) return TicketError::wrong_state;
    if (t->state != TicketState::resolved) return TicketError::wrong_state;
    t->state = TicketState::closed;
    t->closed_at = now;
    append_system(*t, "closed", now);
    return TicketError::none;
  }

  // Closes every resolved ticket whose reopen window has passed. Returns ids.
  [[nodiscard]] std::vector<std::string> sweep(std::uint64_t now) {
    std::vector<std::string> closed;
    for (auto& entry : tickets_) {
      Ticket& t = entry.second;
      if (t.state == TicketState::resolved && t.resolved_at &&
          now > *t.resolved_at + kTicketReopenWindow) {
        t.state = TicketState::closed;
        t.closed_at = now;
        append_system(t, "closed", now);
        closed.push_back(t.id);
      }
    }
    return closed;
  }

  [[nodiscard]] const Ticket* find(std::string_view id) const {
    const auto it = tickets_.find(std::string(id));
    return it == tickets_.end() ? nullptr : &it->second;
  }

  [[nodiscard]] std::size_t open_count(std::string_view player_id) const {
    std::size_t n = 0;
    for (const auto& entry : tickets_) {
      if (entry.second.player_id == player_id && entry.second.is_open()) ++n;
    }
    return n;
  }

  // Agent work queue: open tickets, urgent first, then oldest first.
  [[nodiscard]] std::vector<std::string> queue() const {
    std::vector<const Ticket*> open;
    for (const auto& entry : tickets_) {
      if (entry.second.is_open()) open.push_back(&entry.second);
    }
    std::stable_sort(open.begin(), open.end(), [](const Ticket* a, const Ticket* b) {
      if (a->priority != b->priority) {
        return static_cast<int>(a->priority) > static_cast<int>(b->priority);
      }
      if (a->opened_at != b->opened_at) return a->opened_at < b->opened_at;
      return a->id < b->id;
    });
    std::vector<std::string> ids;
    ids.reserve(open.size());
    for (const Ticket* t : open) ids.push_back(t->id);
    return ids;
  }

  [[nodiscard]] std::vector<std::string> breached(std::uint64_t now) const {
    std::vector<std::string> ids;
    for (const auto& entry : tickets_) {
      if (entry.second.sla_breached(now)) ids.push_back(entry.second.id);
    }
    return ids;
  }

  [[nodiscard]] std::size_t size() const { return tickets_.size(); }

 private:
  Ticket* find_mut(std::string_view id) {
    const auto it = tickets_.find(std::string(id));
    return it == tickets_.end() ? nullptr : &it->second;
  }

  static void append_system(Ticket& t, std::string_view event, std::uint64_t now) {
    TicketMessage m;
    m.author = TicketAuthor::system;
    m.author_id = "system";
    m.body.assign(event);
    m.at = now;
    m.internal_note = true;
    t.thread.push_back(std::move(m));
  }

  std::map<std::string, Ticket> tickets_;
};

}  // namespace poko::ops
