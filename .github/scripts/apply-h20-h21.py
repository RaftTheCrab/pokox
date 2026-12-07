from pathlib import Path

# Existing workflow files do not always fire on the commit that creates them;
# this follow-up edit triggers the already-present runner on main.
HOST = Path("server/host/include/poko/host/host.hpp")


def replace_once(text: str, old: str, new: str, label: str) -> str:
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"{label}: expected one match, found {count}")
    return text.replace(old, new)


text = HOST.read_text()

text = replace_once(
    text,
    '''    drain_queue(out, now_sec);

    for (auto& [id, session] : sessions_) {
''',
    '''    [[maybe_unused]] const auto pruned_reconnect_sessions = reconnect_.prune(now_sec);
    drain_queue(out, now_sec);

    for (auto& [id, session] : sessions_) {
''',
    "tick prune before drain",
)

text = replace_once(
    text,
    '''    if (!pit->second.queued_request_id.empty()) {
      [[maybe_unused]] const bool dequeued = queue_.remove(kRealm, pit->second.queued_request_id);
    }
    peers_.erase(pit);
''',
    '''    if (!pit->second.queued_request_id.empty()) {
      queued_peer_.erase(pit->second.queued_request_id);
      [[maybe_unused]] const bool dequeued = queue_.remove(kRealm, pit->second.queued_request_id);
    }
    peers_.erase(pit);
''',
    "peer_disconnected queue index cleanup",
)

text = replace_once(
    text,
    '''    p.version = version;
    p.queued_request_id.clear();
    p.seen_seqs.clear();
''',
    '''    p.version = version;
    if (!p.queued_request_id.empty()) queued_peer_.erase(p.queued_request_id);
    p.queued_request_id.clear();
    p.seen_seqs.clear();
''',
    "attach clears queue index",
)

text = replace_once(
    text,
    '''    if (!p.queued_request_id.empty()) {
      [[maybe_unused]] const bool dequeued = queue_.remove(kRealm, p.queued_request_id);
    }
    p.session_id = 0;
''',
    '''    if (!p.queued_request_id.empty()) {
      queued_peer_.erase(p.queued_request_id);
      [[maybe_unused]] const bool dequeued = queue_.remove(kRealm, p.queued_request_id);
    }
    p.session_id = 0;
''',
    "leave queue index cleanup",
)

text = replace_once(
    text,
    '''    p.queued_request_id = std::move(request_id);
    p.version = version;
    return queued_reply(p, now_sec);
''',
    '''    p.queued_request_id = std::move(request_id);
    queued_peer_[p.queued_request_id] = peer_key;
    p.version = version;
    return queued_reply(p, now_sec);
''',
    "join_new queue index insert",
)

text = replace_once(
    text,
    '''      Peer* p = nullptr;
      std::string key;
      for (auto& [k, peer] : peers_)
        if (peer.queued_request_id == e.request_id) { p = &peer; key = k; break; }
      if (p == nullptr || p->user_id.empty()) continue; // departed while queued
''',
    '''      const auto qit = queued_peer_.find(e.request_id);
      if (qit == queued_peer_.end()) continue; // departed while queued
      const std::string key = qit->second;
      queued_peer_.erase(qit);
      const auto pit = peers_.find(key);
      if (pit == peers_.end()) continue;
      Peer* p = &pit->second;
      if (p->queued_request_id != e.request_id || p->user_id.empty()) continue; // departed while queued
''',
    "drain queue indexed lookup",
)

text = replace_once(
    text,
    '''  std::map<std::string, Peer> peers_;
  std::map<std::uint32_t, HostSession> sessions_;
''',
    '''  std::map<std::string, Peer> peers_;
  std::map<std::string, std::string> queued_peer_; // request id -> peer key
  std::map<std::uint32_t, HostSession> sessions_;
''',
    "queued peer index member",
)

HOST.write_text(text)
print("H20/H21 host patch applied")
