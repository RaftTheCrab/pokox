// IDN-05: ban evasion through the device graph. Accounts that share a device
// fingerprint or a payment path form one cluster; when one account in a
// cluster is banned, the rest of the cluster is surfaced for review. The
// graph never bans on its own (spec 09/17: every signal opens a case).
#ifndef POKO_IDENTITY_DEVICE_GRAPH_HPP
#define POKO_IDENTITY_DEVICE_GRAPH_HPP

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace poko::identity {

enum class LinkKind : std::uint8_t { device, payment };

struct ClusterReport {
  std::string cluster_id;
  std::vector<std::string> accounts;         // sorted, includes this one
  std::vector<std::string> banned_accounts;  // sorted
  bool flagged = false;                      // a banned account is present
};

class DeviceGraph {
 public:
  void link(std::string_view account, std::string_view signal, LinkKind kind) {
    const int account_node = node("account:" + std::string(account));
    const char* prefix =
        kind == LinkKind::device ? "device:" : "payment:";
    const int signal_node = node(prefix + std::string(signal));
    unite(account_node, signal_node);
    accounts_.insert(std::string(account));
  }

  void ban(std::string_view account) {
    const std::string name(account);
    accounts_.insert(name);
    banned_.insert(name);
  }

  [[nodiscard]] bool is_banned(std::string_view account) const {
    return banned_.count(std::string(account)) != 0;
  }

  // Stable for a cluster: the smallest account id it contains.
  [[nodiscard]] std::string cluster_id(std::string_view account) const {
    const ClusterReport report = inspect(account);
    return report.cluster_id;
  }

  [[nodiscard]] ClusterReport inspect(std::string_view account) const {
    ClusterReport report;
    const std::string name(account);
    const int root = find(node_of(account));
    for (const std::string& other : accounts_) {
      if (find(node_of(other)) != root) continue;
      report.accounts.push_back(other);
      if (banned_.count(other) != 0) report.banned_accounts.push_back(other);
    }
    std::sort(report.accounts.begin(), report.accounts.end());
    std::sort(report.banned_accounts.begin(), report.banned_accounts.end());
    if (report.accounts.empty()) {
      report.accounts.push_back(name);
    }
    report.cluster_id = "cluster:" + report.accounts.front();
    report.flagged = report.accounts.size() > 1 &&
                     !report.banned_accounts.empty();
    return report;
  }

  // Every distinct cluster that contains a banned account, sorted by id.
  [[nodiscard]] std::vector<ClusterReport> flagged_clusters() const {
    std::vector<ClusterReport> out;
    std::set<std::string> seen;
    for (const std::string& account : accounts_) {
      const ClusterReport report = inspect(account);
      if (!report.flagged) continue;
      if (seen.insert(report.cluster_id).second) out.push_back(report);
    }
    std::sort(out.begin(), out.end(),
              [](const ClusterReport& a, const ClusterReport& b) {
                return a.cluster_id < b.cluster_id;
              });
    return out;
  }

 private:
  int node(std::string_view name) {
    const auto found = ids_.find(std::string(name));
    if (found != ids_.end()) return found->second;
    const int id = static_cast<int>(parent_.size());
    ids_.emplace(std::string(name), id);
    parent_.push_back(id);
    rank_.push_back(0);
    return id;
  }

  int node_of(std::string_view account) const {
    const auto found = ids_.find("account:" + std::string(account));
    return found == ids_.end() ? -1 : found->second;
  }

  int find(int id) const {
    if (id < 0) return -1;
    while (parent_[static_cast<std::size_t>(id)] != id) {
      id = parent_[static_cast<std::size_t>(id)];
    }
    return id;
  }

  void unite(int a, int b) {
    int root_a = find(a);
    int root_b = find(b);
    if (root_a < 0 || root_b < 0 || root_a == root_b) return;
    auto& pa = parent_[static_cast<std::size_t>(root_a)];
    auto& pb = parent_[static_cast<std::size_t>(root_b)];
    auto& ra = rank_[static_cast<std::size_t>(root_a)];
    auto& rb = rank_[static_cast<std::size_t>(root_b)];
    if (ra < rb) {
      pa = root_b;
    } else if (ra > rb) {
      pb = root_a;
    } else {
      pb = root_a;
      ++ra;
    }
  }

  std::map<std::string, int> ids_;
  std::vector<int> parent_;
  std::vector<int> rank_;
  std::set<std::string> accounts_;
  std::set<std::string> banned_;
};

}  // namespace poko::identity

#endif  // POKO_IDENTITY_DEVICE_GRAPH_HPP
