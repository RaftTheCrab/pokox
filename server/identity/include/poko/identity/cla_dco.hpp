// COM-02: CLA and DCO enforcement (spec 18, docs/legal/Contributor-CLA.md).
// A contributor keeps copyright and grants PokoX a perpetual, worldwide,
// royalty-free licence at the current agreement version. Every commit must
// carry a DCO `Signed-off-by` trailer matching its author; one unsigned commit
// rejects the whole submission, and a refused submission records nothing.
#ifndef POKO_IDENTITY_CLA_DCO_HPP
#define POKO_IDENTITY_CLA_DCO_HPP

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::identity {

// Bumped with docs/legal/Contributor-CLA.md. A stale acceptance is not current.
inline constexpr std::uint32_t kClaVersion = 1;

// The grant in the CLA: the contributor keeps copyright and licenses the work
// on these terms.
struct ClaGrant {
  bool keeps_copyright = true;
  bool perpetual = true;
  bool worldwide = true;
  bool non_exclusive = true;
  bool no_charge = true;
  bool royalty_free = true;
  bool irrevocable = true;
  bool sublicensable = true;
};

struct ClaAcceptance {
  std::string contributor;
  std::uint32_t version = 0;
  ClaGrant grant;
};

class ClaRegistry {
 public:
  ClaAcceptance accept(std::string contributor, std::uint32_t version) {
    if (contributor.empty()) throw std::invalid_argument("contributor is required");
    if (version != kClaVersion) throw std::runtime_error("cla version is not current");
    std::lock_guard<std::mutex> lock(mutex_);
    ClaAcceptance record{std::move(contributor), version, {}};
    accepts_[record.contributor] = record;
    return record;
  }

  std::optional<ClaAcceptance> find(const std::string& contributor) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = accepts_.find(contributor);
    if (it == accepts_.end()) return std::nullopt;
    return it->second;
  }

  bool current(const std::string& contributor) const {
    const auto record = find(contributor);
    return record.has_value() && record->version == kClaVersion;
  }

 private:
  mutable std::mutex mutex_;
  std::map<std::string, ClaAcceptance> accepts_;
};

struct Commit {
  std::string sha;
  std::string author_name;
  std::string author_email;
  std::string message;
};

struct SignOffResult {
  bool accepted = false;
  std::string reason;
};

namespace detail {

inline std::string_view trim(std::string_view value) {
  const auto first = value.find_first_not_of(" \t");
  if (first == std::string_view::npos) return {};
  const auto last = value.find_last_not_of(" \t");
  return value.substr(first, last - first + 1);
}

// A trailer paragraph is one or more `Key: value` lines and nothing else.
inline bool is_trailer_line(std::string_view line) {
  const auto colon = line.find(':');
  if (colon == std::string_view::npos || colon == 0 || colon + 2 > line.size()) return false;
  if (line[colon + 1] != ' ') return false;
  for (std::size_t i = 0; i < colon; ++i) {
    const char c = line[i];
    const bool key_char = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                          (c >= '0' && c <= '9') || c == '-';
    if (!key_char) return false;
  }
  return true;
}

inline SignOffResult parse_sign_off(std::string_view value, std::string_view author_name,
                                    std::string_view author_email) {
  const auto open = value.rfind('<');
  const auto close = value.rfind('>');
  if (open == std::string_view::npos || close == std::string_view::npos || close < open) {
    return {false, "dco sign-off malformed"};
  }
  if (!trim(value.substr(close + 1)).empty()) return {false, "dco sign-off malformed"};
  const auto name = trim(value.substr(0, open));
  const auto email = trim(value.substr(open + 1, close - open - 1));
  if (name.empty() || email.empty() || email.find('@') == std::string_view::npos) {
    return {false, "dco sign-off malformed"};
  }
  if (name != trim(author_name) || email != trim(author_email)) {
    return {false, "dco sign-off does not match the author"};
  }
  return {true, {}};
}

}  // namespace detail

// DCO 1.1: the trailer paragraph (the lines after the last blank line) must
// carry `Signed-off-by: Name <email>` naming the commit author. A `Signed-off-by`
// mentioned in the body is not a trailer and does not count.
inline SignOffResult verify_dco(const Commit& commit) {
  if (commit.sha.empty()) return {false, "commit sha is required"};

  std::string message = commit.message;
  for (std::size_t i = 0; i + 1 < message.size(); ++i) {
    if (message[i] == '\r' && message[i + 1] == '\n') message.erase(i, 1);
  }

  while (!message.empty() && message.back() == '\n') message.pop_back();
  if (message.empty()) return {false, "dco sign-off missing"};

  std::size_t block_start = 0;
  const auto separator = message.rfind("\n\n");
  if (separator != std::string::npos) block_start = separator + 2;

  std::vector<std::string_view> trailers;
  std::string_view block(message);
  block.remove_prefix(block_start);
  std::size_t cursor = 0;
  while (cursor <= block.size()) {
    const auto newline = block.find('\n', cursor);
    const auto line = block.substr(cursor, newline == std::string_view::npos ? std::string_view::npos
                                                                             : newline - cursor);
    if (!line.empty()) trailers.push_back(line);
    if (newline == std::string_view::npos) break;
    cursor = newline + 1;
  }
  for (const auto line : trailers) {
    if (!detail::is_trailer_line(line)) return {false, "dco sign-off missing"};
  }

  bool found = false;
  SignOffResult failure{false, "dco sign-off does not match the author"};
  for (const auto line : trailers) {
    const auto colon = line.find(':');
    if (line.substr(0, colon) != "Signed-off-by") continue;
    found = true;
    const auto result =
        detail::parse_sign_off(line.substr(colon + 1), commit.author_name, commit.author_email);
    if (result.accepted) return result;
    failure = result;
  }
  if (!found) return {false, "dco sign-off missing"};
  return failure;
}

// All-or-nothing: the first unsigned or mismatched commit refuses the whole set.
inline SignOffResult verify_commits(const std::vector<Commit>& commits) {
  if (commits.empty()) return {false, "no commits"};
  for (const auto& commit : commits) {
    auto result = verify_dco(commit);
    if (!result.accepted) return {false, "commit " + commit.sha + ": " + result.reason};
  }
  return {true, {}};
}

struct SubmissionResult {
  bool accepted = false;
  std::string reason;
};

// A submission needs the current CLA and a matching sign-off on every commit.
class ContributionGate {
 public:
  explicit ContributionGate(ClaRegistry& cla) : cla_(cla) {}

  // The rules without the tally: a caller that must clear another check (the
  // onboarding ladder's portal review) verifies first, records only after it.
  SubmissionResult verify(const std::string& contributor, const std::vector<Commit>& commits) const {
    if (contributor.empty()) return {false, "contributor is required"};
    if (!cla_.current(contributor)) return {false, "cla is not accepted at the current version"};
    auto review = verify_commits(commits);
    if (!review.accepted) return {false, review.reason};
    return {true, {}};
  }

  SubmissionResult submit(const std::string& contributor, const std::vector<Commit>& commits) {
    auto verified = verify(contributor, commits);
    if (!verified.accepted) return verified;
    record(commits);
    return verified;
  }

  // Counts a verified submission. record() never refuses, so callers must only
  // reach it once every check that can throw has passed.
  void record(const std::vector<Commit>& commits) {
    std::lock_guard<std::mutex> lock(mutex_);
    accepted_commits_ += commits.size();
  }

  std::size_t accepted_commits() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return accepted_commits_;
  }

 private:
  ClaRegistry& cla_;
  mutable std::mutex mutex_;
  std::size_t accepted_commits_ = 0;
};

}  // namespace poko::identity

#endif  // POKO_IDENTITY_CLA_DCO_HPP
