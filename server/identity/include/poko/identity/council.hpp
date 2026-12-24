// COM-06: community council election (spec 18). Trusted contributors stand and
// vote once per ballot; the top five by votes (ties broken by account id) sit
// for a term. The council is advisory only: it can publish advice, never ban,
// suspend, set balances or publish releases — those stay with moderation and
// release authority.
#ifndef POKO_IDENTITY_COUNCIL_HPP
#define POKO_IDENTITY_COUNCIL_HPP

#include <algorithm>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "poko/identity/onboarding.hpp"

namespace poko::identity {

inline constexpr int kCouncilSeats = 5;
inline constexpr std::uint64_t kElectionTicks = 7ull * 24 * 60 * 60;
inline constexpr std::uint64_t kTermTicks = 180ull * 24 * 60 * 60;
inline constexpr std::size_t kMaxTopicLength = 64;
inline constexpr std::size_t kMaxAdviceLength = 280;

struct Advice {
  std::string author;
  std::string topic;
  std::string text;
};

class CommunityCouncil {
 public:
  explicit CommunityCouncil(OnboardingLadder& ladder) : ladder_(ladder) {}

  // One ballot at a time, and never while a term is still running.
  void open(std::uint64_t now) {
    if (open_) throw std::runtime_error("an election is already open");
    if (now < term_ends_) throw std::runtime_error("a council term is still running");
    open_ = true;
    opened_ = now;
    closes_ = now + kElectionTicks;
    nominees_.clear();
    ballots_.clear();
  }

  void nominate(const std::string& user_id, std::uint64_t now) {
    require_open(now);
    require_trusted(user_id);
    if (std::find(nominees_.begin(), nominees_.end(), user_id) != nominees_.end()) {
      throw std::runtime_error("candidate is already nominated");
    }
    nominees_.push_back(user_id);
  }

  void vote(const std::string& voter, const std::string& candidate, std::uint64_t now) {
    require_open(now);
    require_trusted(voter);
    if (voter == candidate) throw std::runtime_error("self-vote is not allowed");
    if (std::find(nominees_.begin(), nominees_.end(), candidate) == nominees_.end()) {
      throw std::runtime_error("candidate is not nominated");
    }
    if (ballots_.count(voter) != 0) throw std::runtime_error("one ballot per contributor");
    ballots_[voter] = candidate;
  }

  // Closes after the window, seats the top kCouncilSeats, and starts the term.
  // A ballot with no nominees seats nobody and starts no term.
  std::vector<std::string> close(std::uint64_t now) {
    if (!open_) throw std::runtime_error("no election is open");
    if (now < closes_) throw std::runtime_error("the ballot is still open");
    open_ = false;
    std::map<std::string, int> tally;
    for (const auto& ballot : ballots_) ++tally[ballot.second];
    std::vector<std::string> ranked = nominees_;
    std::sort(ranked.begin(), ranked.end(), [&](const std::string& a, const std::string& b) {
      const auto votes = [&](const std::string& id) {
        const auto found = tally.find(id);
        return found == tally.end() ? 0 : found->second;
      };
      if (votes(a) != votes(b)) return votes(a) > votes(b);
      return a < b;
    });
    members_.clear();
    for (std::size_t i = 0; i < ranked.size() && i < static_cast<std::size_t>(kCouncilSeats); ++i) {
      members_.push_back(ranked[i]);
    }
    term_ends_ = members_.empty() ? 0 : now + kTermTicks;
    return members_;
  }

  std::vector<std::string> members(std::uint64_t now) const {
    if (now >= term_ends_) return {};
    return members_;
  }

  bool is_member(const std::string& user_id, std::uint64_t now) const {
    if (now >= term_ends_) return false;
    return std::find(members_.begin(), members_.end(), user_id) != members_.end();
  }

  // The council's only output: advice. Members cannot act on the platform.
  Advice advise(const std::string& user_id, const std::string& topic, const std::string& text,
                std::uint64_t now) const {
    if (!is_member(user_id, now)) throw std::runtime_error("only a sitting member can advise");
    if (topic.empty() || topic.size() > kMaxTopicLength) {
      throw std::runtime_error("advice topic is out of bounds");
    }
    if (text.empty() || text.size() > kMaxAdviceLength) {
      throw std::runtime_error("advice text is out of bounds");
    }
    return Advice{user_id, topic, text};
  }

 private:
  void require_open(std::uint64_t now) const {
    if (!open_) throw std::runtime_error("no election is open");
    if (now < opened_ || now >= closes_) throw std::runtime_error("the ballot is closed");
  }

  void require_trusted(const std::string& user_id) const {
    const auto rung = ladder_.status(user_id).rung;
    if (static_cast<int>(rung) < static_cast<int>(OnboardingRung::trusted)) {
      throw std::runtime_error("only a trusted contributor can take part");
    }
  }

  OnboardingLadder& ladder_;
  bool open_ = false;
  std::uint64_t opened_ = 0;
  std::uint64_t closes_ = 0;
  std::uint64_t term_ends_ = 0;
  std::vector<std::string> nominees_;
  std::map<std::string, std::string> ballots_;
  std::vector<std::string> members_;
};

}  // namespace poko::identity

#endif  // POKO_IDENTITY_COUNCIL_HPP
