// P2: friend-list storage, colocated with AccountStore so the P3
// presence/chat wave consumes this interface without reshaping. States are
// owned by P3's semantics; this layer treats them as opaque strings.
#ifndef POKO_IDENTITY_FRIEND_STORE_HPP
#define POKO_IDENTITY_FRIEND_STORE_HPP

#include <string>
#include <vector>

namespace poko::identity {

struct FriendEdge {
  std::string user_id;   // the owner of this edge
  std::string friend_id; // the other account
  std::string state;     // e.g. "pending" | "accepted" | "blocked" (P3 owns the vocabulary)
};

class FriendStore {
 public:
  virtual ~FriendStore() = default;
  // Idempotent upsert of one edge: re-adding updates the state.
  virtual void add_friend(const std::string& user_id, const std::string& friend_id,
                          const std::string& state) = 0;
  [[nodiscard]] virtual std::vector<FriendEdge> list_friends(const std::string& user_id) = 0;
};

} // namespace poko::identity

#endif
