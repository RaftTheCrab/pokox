from pathlib import Path


def replace_once(path: str, old: str, new: str) -> None:
    p = Path(path)
    text = p.read_text()
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"{path}: expected one match, found {count}")
    p.write_text(text.replace(old, new))


replace_once(
    "server/matchmaker/include/poko/matchmaker/allocator.hpp",
    '''  // Deterministic nonce: tick, session and slot mixed (splitmix-style).
  // Two tickets for the same session never share a nonce; nothing random.
  // The client id keeps two players who joined in the same second on distinct
  // single-use nonces, so both can present their own credential later.
  [[nodiscard]] static std::uint64_t nonce_for(std::uint64_t tick, std::uint32_t session, std::uint32_t slot,
                                               std::uint32_t client_id = 0) {
    std::uint64_t z = tick * 0x9e3779b97f4a7c15ULL ^ (static_cast<std::uint64_t>(session) << 32) ^ slot;
    z ^= static_cast<std::uint64_t>(client_id) * 0xff51afd7ed558ccdULL;
    z ^= z >> 33; z *= 0xff51afd7ed558ccdULL; z ^= z >> 33;
    return z;
  }
''',
    '''  // Keyed deterministic nonce. The fields are public, so a public hash
  // would not be a credential: domain-separated HMAC makes the value
  // unguessable without the ticket secret while keeping tests reproducible.
  [[nodiscard]] std::uint64_t nonce_for(std::uint64_t tick, std::uint32_t session, std::uint32_t slot,
                                        std::uint32_t client_id = 0) const {
    std::array<std::uint8_t, 28> body{'P', 'O', 'K', 'O', 'N', 'O', 'N', 'C'};
    auto put32 = [&](std::size_t off, std::uint32_t v) {
      for (int i = 0; i < 4; ++i) body[off + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    auto put64 = [&](std::size_t off, std::uint64_t v) {
      for (int i = 0; i < 8; ++i) body[off + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v >> (8 * i));
    };
    put64(8, tick);
    put32(16, session);
    put32(20, slot);
    put32(24, client_id);
    const auto digest = poko::net::hmac_sha256(key_, body.data(), body.size());
    std::uint64_t nonce = 0;
    for (int i = 0; i < 8; ++i) nonce |= static_cast<std::uint64_t>(digest[static_cast<std::size_t>(i)]) << (8 * i);
    return nonce;
  }
''',
)

replace_once(
    "server/matchmaker/include/poko/matchmaker/reconnect.hpp",
    '''    std::uint64_t last_accepted_tick = 0; // the game plane's resume point
    bool active = true;                   // a departed player ends the session
''',
    '''    std::uint64_t last_accepted_tick = 0; // the game plane's resume point
    bool active = true;                   // a departed player ends the session
    std::map<std::uint32_t, std::uint64_t> outstanding_nonces; // client id -> latest issued credential
''',
)
replace_once(
    "server/matchmaker/include/poko/matchmaker/reconnect.hpp",
    '''      slot_gone,          // slot dead/draining: rejoin the queue
      nonce_reused,
      inactive
''',
    '''      slot_gone,          // slot dead/draining: rejoin the queue
      invalid_nonce,
      nonce_reused,
      inactive
''',
)
replace_once(
    "server/matchmaker/include/poko/matchmaker/reconnect.hpp",
    '''  void register_session(const Session& s) { sessions_[s.session_id] = s; }

  [[nodiscard]] const Session* session(std::uint32_t session_id) const {
''',
    '''  void register_session(const Session& s) { sessions_[s.session_id] = s; }

  // Record the opaque credential handed to one authority client. A client
  // has at most one outstanding reconnect nonce; reissuing replaces it.
  [[nodiscard]] bool record_issued_nonce(std::uint32_t session_id, std::uint32_t client_id,
                                         std::uint64_t nonce) {
    const auto it = sessions_.find(session_id);
    if (it == sessions_.end() || !it->second.active || client_id == 0 || nonce == 0) return false;
    it->second.outstanding_nonces[client_id] = nonce;
    return true;
  }

  [[nodiscard]] const Session* session(std::uint32_t session_id) const {
''',
)
replace_once(
    "server/matchmaker/include/poko/matchmaker/reconnect.hpp",
    '''  [[nodiscard]] Result reconnect(std::uint32_t session_id, std::uint64_t nonce, std::uint64_t now_tick,
                                 std::uint32_t client_id = 0) {
    Result r;
    const auto* s = session(session_id);
    if (!s) return r; // generic: unknown session
    if (!s->active) { r.kind = Result::Kind::inactive; return r; }

    const std::string key = std::to_string(session_id) + ":" + std::to_string(nonce);
    if (used_nonces_.count(key)) { r.kind = Result::Kind::nonce_reused; return r; }

    if (now_tick > s->last_accepted_tick + kReconnectWindowTicks) {
      r.kind = Result::Kind::window_closed;
      used_nonces_.insert(key); // a failed attempt still burns the nonce
      return r;
    }

    const auto* slot = registry_.find(std::to_string(s->slot_id));
    if (!slot || (slot->state != SlotRegistry::State::ready && slot->state != SlotRegistry::State::full)) {
      r.kind = Result::Kind::slot_gone; // "if the slot died, rejoin the queue"
      used_nonces_.insert(key);
      return r;
    }

    r.kind = Result::Kind::reconnected;
    r.resume_tick = s->last_accepted_tick; // same tick: the plane resumes exactly here
    r.ticket = signer_.issue(s->session_id, s->slot_id, s->version, now_tick, client_id);
    used_nonces_.insert(key);
    return r;
  }
''',
    '''  [[nodiscard]] Result reconnect(std::uint32_t session_id, std::uint64_t nonce, std::uint64_t now_tick,
                                 std::uint32_t client_id = 0) {
    Result r;
    const auto session_it = sessions_.find(session_id);
    if (session_it == sessions_.end()) return r; // generic: unknown session
    Session& s = session_it->second;
    if (!s.active) { r.kind = Result::Kind::inactive; return r; }

    const std::string key = std::to_string(session_id) + ":" + std::to_string(nonce);
    if (used_nonces_.count(key)) { r.kind = Result::Kind::nonce_reused; return r; }

    const auto outstanding = s.outstanding_nonces.find(client_id);
    if (client_id == 0 || outstanding == s.outstanding_nonces.end() || outstanding->second != nonce) {
      r.kind = Result::Kind::invalid_nonce;
      return r;
    }

    // A valid presented credential is single-use even when the window or
    // slot check fails. Invalid attacker-chosen values are never retained.
    s.outstanding_nonces.erase(outstanding);
    used_nonces_.insert(key);

    if (now_tick > s.last_accepted_tick + kReconnectWindowTicks) {
      r.kind = Result::Kind::window_closed;
      return r;
    }

    const auto* slot = registry_.find(std::to_string(s.slot_id));
    if (!slot || (slot->state != SlotRegistry::State::ready && slot->state != SlotRegistry::State::full)) {
      r.kind = Result::Kind::slot_gone; // "if the slot died, rejoin the queue"
      return r;
    }

    r.kind = Result::Kind::reconnected;
    r.resume_tick = s.last_accepted_tick; // same tick: the plane resumes exactly here
    r.ticket = signer_.issue(s.session_id, s.slot_id, s.version, now_tick, client_id);
    s.outstanding_nonces[client_id] = r.ticket.nonce;
    return r;
  }
''',
)

replace_once(
    "server/host/include/poko/host/host.hpp",
    '''    if (verb == "RECONNECT") {
      if (tok.size() < 3) return bytes_of("ERR reconnect");
      std::uint32_t session_id = 0;
      std::uint64_t nonce = 0;
      if (!parse_u32(tok[1], session_id) || !parse_u64(tok[2], nonce)) return bytes_of("ERR reconnect");
      return reconnect(peer_key, session_id, nonce, now_sec);
    }
''',
    '''    if (verb == "RECONNECT") {
      const auto pit = peers_.find(peer_key);
      if (pit == peers_.end() || pit->second.user_id.empty()) return bytes_of("ERR sign-in-first");
      if (tok.size() < 3) return bytes_of("ERR reconnect");
      std::uint32_t session_id = 0;
      std::uint64_t nonce = 0;
      if (!parse_u32(tok[1], session_id) || !parse_u64(tok[2], nonce)) return bytes_of("ERR reconnect");
      return reconnect(peer_key, session_id, nonce, now_sec);
    }
''',
)
replace_once(
    "server/host/include/poko/host/host.hpp",
    '''    p.nonce = ticket.nonce;
    // The ticket MAC is per session (same second, same slot -> same MAC),
''',
    '''    p.nonce = ticket.nonce;
    [[maybe_unused]] const bool nonce_recorded =
        reconnect_.record_issued_nonce(session->session_id, p.client_id, ticket.nonce);
    // The ticket MAC is per session (same second, same slot -> same MAC),
''',
)
replace_once(
    "server/host/include/poko/host/host.hpp",
    '''  // Reconnect: the ticket nonce is the credential; the flow refuses
  // unknown/inactive sessions, reused nonces and closed windows.
  [[nodiscard]] std::vector<std::uint8_t> reconnect(const std::string& peer_key, std::uint32_t session_id,
                                                    std::uint64_t nonce, std::uint64_t now_sec) {
    const std::string user = peers_[peer_key].user_id;
    std::uint32_t seat = 0;
    if (!user.empty()) {
      const auto sit = sessions_.find(session_id);
      if (sit != sessions_.end()) {
        const auto uit = sit->second.user_clients.find(user);
        if (uit != sit->second.user_clients.end()) seat = uit->second;
      }
    }
    const auto r = reconnect_.reconnect(session_id, nonce, now_sec, seat);
    if (r.kind != matchmaker::ReconnectFlow::Result::Kind::reconnected) return bytes_of("ERR reconnect");

    // Only this user's earlier endpoint loses the session (the client moved
    // devices); the other players in the same session keep their seats. The
    // client id itself moves to the new endpoint, so `attach` reuses it. An
    // endpoint that never signed in presents the ticket alone, so it takes
    // over the session the old way and the old client is removed.
    for (auto it = peers_.begin(); it != peers_.end();) {
      if (it->first != peer_key && it->second.session_id == session_id &&
          (user.empty() || it->second.user_id == user)) {
        auto sit = sessions_.find(session_id);
        if (sit != sessions_.end()) {
          if (user.empty()) {
            if (it->second.client_id != 0) sit->second.game.authority().remove_client(it->second.client_id);
            sit->second.user_clients.erase(it->second.user_id);
          }
          sit->second.clients.erase(it->first);
        }
        it = peers_.erase(it);
      } else {
        ++it;
      }
    }

    const std::uint32_t slot_num = r.ticket.slot_id;
    const std::uint32_t version = r.ticket.version;
    if (sessions_.count(session_id) == 0) {
      // The host restarted since the drop: rebuild the session from the
      // schema at the reconnect flow's slot, keeping the same session id.
      next_session_id_ = std::max<std::uint64_t>(next_session_id_, session_id + 1);
      sessions_.try_emplace(session_id, session_id, slot_num, version, cfg_.schema);
    }
    Peer& p = peers_[peer_key];
    attach(p, peer_key, slot_num, version, now_sec);
    const auto it = sessions_.find(session_id);
    const auto resume = it == sessions_.end() ? 0 : it->second.game.authority().tick_number();
    return bytes_of("OK RECONNECT " + std::to_string(session_id) + " " + std::to_string(slot_num) + " " +
                    std::to_string(version) + " " + std::to_string(nonce) + " " + to_hex(p.frame_key) + " " +
                    std::to_string(resume));
  }
''',
    '''  // Reconnect requires an authenticated user, that user's authority
  // client in the session, and the exact outstanding nonce for that client.
  [[nodiscard]] std::vector<std::uint8_t> reconnect(const std::string& peer_key, std::uint32_t session_id,
                                                    std::uint64_t nonce, std::uint64_t now_sec) {
    const auto peer_it = peers_.find(peer_key);
    if (peer_it == peers_.end() || peer_it->second.user_id.empty()) return bytes_of("ERR reconnect");
    const std::string user = peer_it->second.user_id;

    std::uint32_t seat = 0;
    const auto sit = sessions_.find(session_id);
    if (sit != sessions_.end()) {
      const auto uit = sit->second.user_clients.find(user);
      if (uit != sit->second.user_clients.end()) seat = uit->second;
    }
    if (seat == 0) return bytes_of("ERR reconnect");

    const auto r = reconnect_.reconnect(session_id, nonce, now_sec, seat);
    if (r.kind != matchmaker::ReconnectFlow::Result::Kind::reconnected) return bytes_of("ERR reconnect");

    // Only this user's earlier endpoint loses the session (the client moved
    // devices); other players and their authority clients keep their seats.
    for (auto it = peers_.begin(); it != peers_.end();) {
      if (it->first != peer_key && it->second.session_id == session_id && it->second.user_id == user) {
        auto session_it = sessions_.find(session_id);
        if (session_it != sessions_.end()) session_it->second.clients.erase(it->first);
        it = peers_.erase(it);
      } else {
        ++it;
      }
    }

    const std::uint32_t slot_num = r.ticket.slot_id;
    const std::uint32_t version = r.ticket.version;
    if (sessions_.count(session_id) == 0) {
      // The host restarted since the drop: rebuild the session from the
      // schema at the reconnect flow's slot, keeping the same session id.
      next_session_id_ = std::max<std::uint64_t>(next_session_id_, session_id + 1);
      sessions_.try_emplace(session_id, session_id, slot_num, version, cfg_.schema);
    }
    Peer& p = peer_it->second;
    attach(p, peer_key, slot_num, version, now_sec);
    const auto it = sessions_.find(session_id);
    const auto resume = it == sessions_.end() ? 0 : it->second.game.authority().tick_number();
    return bytes_of("OK RECONNECT " + std::to_string(session_id) + " " + std::to_string(slot_num) + " " +
                    std::to_string(version) + " " + std::to_string(p.nonce) + " " + to_hex(p.frame_key) + " " +
                    std::to_string(resume));
  }
''',
)

replace_once(
    "server/matchmaker/tests/unit/reconnect_test.cpp",
    '''  // The headline: reconnect inside the window resumes at the same tick
  // and issues a fresh, verifiable ticket.
  const auto ok = rf.reconnect(1000, 0xDEADBEEF, 5020);
  check(ok.kind == RF::Result::Kind::reconnected, "reconnect inside the window succeeds");
  check(ok.resume_tick == 5000, "resume tick is exactly the last accepted tick (same tick)");
  check(ok.ticket.session_id == 1000 && ok.ticket.slot_id == 7 && ok.ticket.version == 3,
        "fresh ticket carries the session identity");
  check(TicketSigner::check(ok.ticket, signer, 5020) == TicketSigner::Check::ok, "new ticket verifies");

  // Nonces are single-use: the same nonce again is refused, even inside
  // the window, and returns no ticket.
  const auto replay = rf.reconnect(1000, 0xDEADBEEF, 5021);
  check(replay.kind == RF::Result::Kind::nonce_reused && replay.resume_tick == 0,
        "reused nonce refused, no resume point");

  // A new nonce after the plane advanced resumes at the new tick.
  rf.advance(1000, 5030);
  const auto later = rf.reconnect(1000, 2, 5040);
  check(later.kind == RF::Result::Kind::reconnected && later.resume_tick == 5030,
        "resume follows the last accepted tick");

  // Window: past 30 s of server time since the last accepted tick.
  rf.advance(1000, 5030);
  const auto late = rf.reconnect(1000, 3, 5061);
  check(late.kind == RF::Result::Kind::window_closed, "past 30 s the window is closed");
  check(rf.reconnect(1000, 3, 5061).kind == RF::Result::Kind::nonce_reused,
        "a window-closed attempt still burned the nonce");
''',
    '''  const auto first = signer.issue(1000, 7, 3, 5000, 1);
  check(rf.record_issued_nonce(1000, 1, first.nonce), "issued nonce recorded for client 1");
  check(rf.reconnect(1000, first.nonce ^ 1ULL, 5020, 1).kind == RF::Result::Kind::invalid_nonce,
        "never-issued nonce refused without burning the real credential");
  check(rf.reconnect(1000, first.nonce, 5020, 2).kind == RF::Result::Kind::invalid_nonce,
        "another client cannot present client 1's credential");

  // The headline: reconnect inside the window resumes at the same tick
  // and issues a fresh, verifiable ticket.
  const auto ok = rf.reconnect(1000, first.nonce, 5020, 1);
  check(ok.kind == RF::Result::Kind::reconnected, "reconnect inside the window succeeds");
  check(ok.resume_tick == 5000, "resume tick is exactly the last accepted tick (same tick)");
  check(ok.ticket.session_id == 1000 && ok.ticket.slot_id == 7 && ok.ticket.version == 3,
        "fresh ticket carries the session identity");
  check(TicketSigner::check(ok.ticket, signer, 5020) == TicketSigner::Check::ok, "new ticket verifies");

  // Nonces are single-use: the same nonce again is refused, even inside
  // the window, and returns no ticket.
  const auto replay = rf.reconnect(1000, first.nonce, 5021, 1);
  check(replay.kind == RF::Result::Kind::nonce_reused && replay.resume_tick == 0,
        "reused nonce refused, no resume point");

  // A new nonce after the plane advanced resumes at the new tick.
  rf.advance(1000, 5030);
  const auto later = rf.reconnect(1000, ok.ticket.nonce, 5040, 1);
  check(later.kind == RF::Result::Kind::reconnected && later.resume_tick == 5030,
        "resume follows the last accepted tick");

  // Window: past 30 s of server time since the last accepted tick.
  rf.advance(1000, 5030);
  const auto late = rf.reconnect(1000, later.ticket.nonce, 5061, 1);
  check(late.kind == RF::Result::Kind::window_closed, "past 30 s the window is closed");
  check(rf.reconnect(1000, later.ticket.nonce, 5061, 1).kind == RF::Result::Kind::nonce_reused,
        "a window-closed attempt still burned the nonce");
''',
)
replace_once(
    "server/matchmaker/tests/unit/reconnect_test.cpp",
    '''  rf.register_session(dying);
  const auto gone = rf.reconnect(2000, 9, 105);
  check(gone.kind == RF::Result::Kind::slot_gone, "dead/draining slot refuses with slot_gone");
''',
    '''  rf.register_session(dying);
  const auto dead_ticket = signer.issue(2000, 8, 0, 100, 1);
  check(rf.record_issued_nonce(2000, 1, dead_ticket.nonce), "dead-slot nonce recorded");
  const auto gone = rf.reconnect(2000, dead_ticket.nonce, 105, 1);
  check(gone.kind == RF::Result::Kind::slot_gone, "dead/draining slot refuses with slot_gone");
''',
)

replace_once(
    "server/matchmaker/tests/unit/allocator_test.cpp",
    '''  TicketSigner other("other-secret");
  check(TicketSigner::check(t1, other, 1000) == TicketSigner::Check::bad_mac, "wrong-signer MAC refused");
''',
    '''  TicketSigner other("other-secret");
  check(other.issue(42, 2, 7, 1000).nonce != t1.nonce, "nonce is keyed by the ticket secret");
  check(TicketSigner::check(t1, other, 1000) == TicketSigner::Check::bad_mac, "wrong-signer MAC refused");
''',
)

replace_once(
    "server/host/tests/unit/host_test.cpp",
    '''  eq(send(host, "d:1", "JOIN req-1", 0), "ERR sign-in-first", "join before sign-in refused");
  const Bytes junk{0x15, 0, 1, 2, 3};
''',
    '''  eq(send(host, "d:1", "JOIN req-1", 0), "ERR sign-in-first", "join before sign-in refused");
  const auto peers_before_reconnect = host.peer_count();
  eq(send(host, "d:1", "RECONNECT 1 1", 0), "ERR sign-in-first", "reconnect before sign-in refused");
  check(host.peer_count() == peers_before_reconnect, "anonymous reconnect does not create a peer record");
  const Bytes junk{0x15, 0, 1, 2, 3};
''',
)
replace_once(
    "server/host/tests/unit/host_test.cpp",
    '''void test_reconnect() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  send(host, "a:1", "SIGNIN alice-fb", 0);
  const auto w = words(send(host, "a:1", "JOIN req-a-1", 1));
  const std::string session = w[2];
  const std::string nonce = w[5];

  // The client dropped and came back on a new endpoint with sessionId+nonce.
  const auto rr = send(host, "b:1", "RECONNECT " + session + " " + nonce, 5);
  starts_with(rr, "OK RECONNECT " + session + " ", "reconnect issues a new ticket on the new endpoint");
  const auto w2 = words(rr);
  check(w2.size() == 8 && w2[3] == "1" && w2[4] == "1" && w2[6].size() == 32,
        "reconnect reply carries slot, version and key");
  check(host.peer_count() == 1, "the old endpoint was dropped");

  Client c;
  c.peer = "b:1";
  c.adopt_ticket(w2);
  const auto snap = c.snap(host.tick(6));
  starts_with(snap, "SNAP ", "resumed client receives the tick stream");
  eq(words(snap)[1], "2", "resume continues at the next commit");

  // Nonces are single-use; ended sessions refuse.
  eq(send(host, "c:1", "RECONNECT " + session + " " + nonce, 7), "ERR reconnect", "reused nonce refused");
  eq(send(host, "b:1", "LEAVE", 8), "OK LEAVE", "resumed client can leave");
  eq(send(host, "d:1", "RECONNECT " + session + " " + nonce, 9), "ERR reconnect", "ended session refuses reconnect");
}
''',
    '''void test_reconnect() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  send(host, "a:1", "SIGNIN alice-fb", 0);
  const auto w = words(send(host, "a:1", "JOIN req-a-1", 1));
  const std::string session = w[2];
  const std::string nonce = w[5];

  // RECONNECT is authenticated and bound to both the user and the exact
  // outstanding nonce. Neither another user nor a made-up nonce can evict
  // the live endpoint or consume Alice's credential.
  send(host, "x:1", "SIGNIN bob-fb", 2);
  eq(send(host, "x:1", "RECONNECT " + session + " " + nonce, 3), "ERR reconnect",
     "another signed-in user cannot steal the session");
  host.peer_disconnected("x:1");

  send(host, "b:1", "SIGNIN alice-fb", 3);
  const auto forged_nonce = std::to_string(std::stoull(nonce) ^ 1ULL);
  eq(send(host, "b:1", "RECONNECT " + session + " " + forged_nonce, 4), "ERR reconnect",
     "never-issued nonce refused");
  check(host.session_clients(static_cast<std::uint32_t>(std::stoul(session))) == 1,
        "failed reconnect leaves the live endpoint attached");

  // The client dropped and came back on a new endpoint with sessionId+nonce.
  const auto rr = send(host, "b:1", "RECONNECT " + session + " " + nonce, 5);
  starts_with(rr, "OK RECONNECT " + session + " ", "reconnect issues a new ticket on the new endpoint");
  const auto w2 = words(rr);
  check(w2.size() == 8 && w2[3] == "1" && w2[4] == "1" && w2[6].size() == 32,
        "reconnect reply carries slot, version and key");
  check(w2[5] != nonce, "successful reconnect rotates the credential");
  check(host.peer_count() == 1, "only the same user's old endpoint was dropped");

  Client c;
  c.peer = "b:1";
  c.adopt_ticket(w2);
  const auto snap = c.snap(host.tick(6));
  starts_with(snap, "SNAP ", "resumed client receives the tick stream");
  eq(words(snap)[1], "2", "resume continues at the next commit");

  // Nonces are single-use; ended sessions refuse even a fresh credential.
  send(host, "c:1", "SIGNIN alice-fb", 7);
  eq(send(host, "c:1", "RECONNECT " + session + " " + nonce, 7), "ERR reconnect", "reused nonce refused");
  eq(send(host, "b:1", "LEAVE", 8), "OK LEAVE", "resumed client can leave");
  send(host, "d:1", "SIGNIN alice-fb", 9);
  eq(send(host, "d:1", "RECONNECT " + session + " " + w2[5], 9), "ERR reconnect",
     "ended session refuses reconnect");
}
''',
)

print("C3/H19 exact-match patch applied")
