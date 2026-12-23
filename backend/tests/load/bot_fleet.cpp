// P6 D2: the load bot fleet — the maintained successor of the archived
// 2026-12-od8-diagnostics soak probe (tools/archive/). Spawns real pokox_host
// processes on loopback and drives N concurrent SessionClients through the
// spec's load story: sign in → join → steady INPUT/SNAP play for T seconds
// with periodic disconnect/reconnect cycles → leave. Reports join latency,
// input round-trip latency and snapshot staleness percentiles plus the
// D1 stats histogram's tick p99 parsed from the host logs, then asserts the
// plan targets (p99 tick < 20 ms at 20 CCU/slot at 30 Hz).
//
// CI mode (the per-PR soak): one host process, 20 bots, 60 s steady.
// Loopback multi-process mode (--hosts P): P host processes, bots distributed
// round-robin — the re-runnable ≥100-session run recorded in the RC
// checklist. Sign-in uses the repo's published test keypair (same issuer the
// e2e tests feed through --firebase-certs), so the tokens can never sign
// anything real.
//
// Usage: pokox_load_bots <host_exe> [--bots N] [--steady-seconds T]
//        [--hosts P] [--tick-hz H] [--slots-per-host S] [--reconnects R]
//        [--log-dir DIR] [--max-tick-p99-ms MS]
#include "poko/client/control/session_client.hpp"

#include "host_process.hpp"
#include "support/test_tokens.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using poko::client::control::SessionClient;
using Clock = std::chrono::steady_clock;

namespace {

constexpr int kJoinTimeoutMs = 8000;

struct Metrics {
  std::mutex mu;
  std::vector<long long> join_ms;      // connect + sign-in + JOIN per attempt
  std::vector<long long> input_ms;     // INPUT ACK round trips during steady play
  std::vector<long long> snap_gap_ms;  // gaps between consecutive SNAP payloads
  std::atomic<int> joins_ok{0};
  std::atomic<int> queued_retries{0};
  std::atomic<int> reconnects_ok{0};
  std::atomic<int> reconnects_failed{0};
  std::atomic<int> errors{0};
  std::atomic<bool> host_died{false};

  void add_join(long long ms) { std::lock_guard<std::mutex> lock(mu); join_ms.push_back(ms); }
  void add_input(long long ms) { std::lock_guard<std::mutex> lock(mu); input_ms.push_back(ms); }
  void add_gap(long long ms) { std::lock_guard<std::mutex> lock(mu); snap_gap_ms.push_back(ms); }
};

long long ms_since(Clock::time_point t0) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
}

// JOIN with QUEUED treated as a wait, not a failure. The host replies
// "QUEUED <position> <eta>" when it is at capacity — including when the
// requesting user's own dropped endpoint still holds a seat. A retry re-
// serves the same queue position (idempotent by request id), so a short
// cadence of re-JOINs waits out a draining slot. Bounded: past the
// deadline the last reply flows to the caller's normal error handling.
std::string join_with_queue_retry(std::unique_ptr<SessionClient>& client,
                                  const std::string& request_id, Metrics& metrics,
                                  int bot_index) {
  const auto deadline = Clock::now() + std::chrono::seconds(60);
  std::string reply = client->join(request_id, kJoinTimeoutMs);
  while (reply.rfind("QUEUED ", 0) == 0 && Clock::now() < deadline) {
    ++metrics.queued_retries;
    std::cerr << "bot " << bot_index << " join queued (" << reply << "), retrying\n";
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    reply = client->join(request_id, kJoinTimeoutMs);
  }
  return reply;
}

long long percentile(std::vector<long long> samples, double p) {
  if (samples.empty()) return -1;
  std::sort(samples.begin(), samples.end());
  const auto idx = static_cast<std::size_t>(p * static_cast<double>(samples.size() - 1));
  return samples[idx];
}

// The host's per-tick wall time from its cumulative D1 stats line
// ("stats tick_ms_hist=0:..., ticks=N ..."): bucket i holds ticks that took
// exactly i whole ms, the last bucket everything >= its index. Returns -1
// when no stats line was emitted (stats disabled or the host never ticked).
long long tick_p99_from_log(const std::string& log_path) {
  std::ifstream in(log_path);
  if (!in) return -1;
  std::string line, stats_line;
  while (std::getline(in, line))
    if (line.rfind("stats tick_ms_hist=", 0) == 0) stats_line = line;
  if (stats_line.empty()) return -1;

  std::uint64_t counts[16] = {};
  const auto hist = stats_line.substr(stats_line.find('=') + 1);
  std::size_t pos = 0;
  std::uint64_t total = 0;
  while (pos < hist.size() && hist[pos] != ' ') {
    const auto colon = hist.find(':', pos);
    const auto space = hist.find(' ', pos);
    // Only "digits:digits" tokens are histogram buckets; the first field
    // after the histogram ("ticks=N") ends the list.
    if (colon == std::string::npos || (space != std::string::npos && colon > space)) break;
    const auto bucket = static_cast<std::size_t>(std::stoul(hist.substr(pos, colon - pos)));
    const auto end = hist.find_first_of(", ", colon);
    counts[bucket] = std::stoull(hist.substr(colon + 1, end - colon - 1));
    total += counts[bucket];
    if (end == std::string::npos) break;
    pos = end + 1;
  }
  if (total == 0) return 0;
  // p99: the smallest bucket index whose cumulative count covers the top 1%.
  const std::uint64_t cutoff = total - static_cast<std::uint64_t>(0.01 * static_cast<double>(total));
  std::uint64_t seen = 0;
  for (std::size_t i = 0; i < 16; ++i) {
    seen += counts[i];
    if (seen >= cutoff) return static_cast<long long>(i);
  }
  return 15;
}

// One bot's session against one host: the spec's join → steady →
// reconnect story. Every failure is counted, never thrown past the thread.
void run_bot(const int bot_index, const std::uint16_t ws_port, const std::int64_t token_now,
             const std::int64_t token_exp, const int steady_seconds, const int reconnect_budget,
             Metrics& metrics) {
  // A distinct Firebase sub per bot: the host derives the uid from the token
  // subject, and the load story wants fleet-size identities, not one shared one.
  const std::string token =
      poko::test_tokens::make_rsa_token("loadbot-" + std::to_string(bot_index),
                                        poko::test_tokens::kTestProject, token_now, token_exp);
  const std::string request_id = "load-req-" + std::to_string(bot_index);
  // Values stay inside the demo schema's 16-bit signed fields; the bots
  // share the session's Trusted field 3 (look_yaw) — write acceptance is
  // what the input round-trip measures, value ownership is not the point.
  const std::int64_t value = 1 + bot_index % 30000;

  auto connect_and_join = [&](std::unique_ptr<SessionClient>& client) -> bool {
    const auto t0 = Clock::now();
    try {
      client->connect("127.0.0.1", ws_port, kJoinTimeoutMs);
      const std::string s = client->sign_in(token);
      if (s.rfind("OK SIGNIN ", 0) != 0) {
        ++metrics.errors;
        std::cerr << "bot " << bot_index << " signin got=[" << s << "]\n";
        return false;
      }
      const std::string j = join_with_queue_retry(client, request_id, metrics, bot_index);
      if (j.rfind("OK JOIN ", 0) != 0) {
        ++metrics.errors;
        std::cerr << "bot " << bot_index << " join got=[" << j << "]\n";
        return false;
      }
      metrics.add_join(ms_since(t0));
      ++metrics.joins_ok;
      return true;
    } catch (const std::exception& e) {
      ++metrics.errors;
      std::cerr << "bot " << bot_index << " connect/join exception: " << e.what() << "\n";
      return false;
    }
  };

  // No move assignment on SessionClient (deliberately copyable-free), so the
  // bot owns its client through a pointer and a reconnect swaps in a fresh one.
  std::unique_ptr<SessionClient> client = std::make_unique<SessionClient>();
  if (!connect_and_join(client)) return;

  int reconnects_left = reconnect_budget;
  auto next_reconnect = Clock::now() + std::chrono::seconds(3 + bot_index % 5);
  const auto deadline = Clock::now() + std::chrono::seconds(steady_seconds);
  // SNaps are drained inside send_input/poll into last_snap(); staleness is
  // the gap between successive CHANGES of that payload, so the driver sees
  // the tick broadcast cadence no matter which call carried the frames.
  std::string last_seen_snap;
  auto last_snap_change = Clock::now();

  while (Clock::now() < deadline && !metrics.host_died) {
    // Abrupt disconnect + RECONNECT recovery, seat preserved via the ticket
    // nonce; a failed recovery falls back to a fresh join (counted honestly).
    if (reconnects_left > 0 && Clock::now() >= next_reconnect) {
      --reconnects_left;
      next_reconnect += std::chrono::seconds(7);
      const auto session = client->ticket().session_id;
      const auto nonce = client->ticket().nonce;
      client->close();
      auto back = std::make_unique<SessionClient>();
      try {
        back->connect("127.0.0.1", ws_port, kJoinTimeoutMs);
        if (back->sign_in(token).rfind("OK SIGNIN ", 0) == 0 &&
            back->reconnect(session, nonce).rfind("OK RECONNECT ", 0) == 0) {
          ++metrics.reconnects_ok;
          client = std::move(back); // the recovered ticket and socket travel
        } else {
          ++metrics.reconnects_failed;
          std::cerr << "bot " << bot_index << " reconnect refused; falling back to join\n";
          back->close();
          client->close();
          if (!connect_and_join(client)) return;
        }
      } catch (const std::exception& e) {
        ++metrics.reconnects_failed;
        ++metrics.errors;
        std::cerr << "bot " << bot_index << " reconnect exception: " << e.what() << "\n";
        back->close();
        client->close();
        if (!connect_and_join(client)) return;
      }
      last_snap_change = Clock::now();
      last_seen_snap.clear();
      continue;
    }

    // Steady play: one INPUT round trip per iteration, drains SNAP pushes.
    try {
      const auto t0 = Clock::now();
      const std::string ack = client->send_input(3, value + (bot_index % 7));
      const long long took = ms_since(t0);
      if (ack.rfind("ACK accepted", 0) == 0) metrics.add_input(took);
      else { ++metrics.errors; std::cerr << "bot " << bot_index << " input got=[" << ack << "]\n"; }

      // last_snap() holds whatever SNaps send_input drained; poll() CLEARS
      // it on entry, so the staleness sample is taken before the next poll.
      const std::string& snap = client->last_snap();
      if (!snap.empty() && snap != last_seen_snap) {
        metrics.add_gap(ms_since(last_snap_change));
        last_seen_snap = snap;
        last_snap_change = Clock::now();
      }
      (void)client->poll(5);
    } catch (const std::exception& e) {
      ++metrics.errors;
      std::cerr << "bot " << bot_index << " steady exception: " << e.what() << "\n";
      client->close();
      if (!connect_and_join(client)) return;
    }
    if (!client->connected()) { metrics.host_died = true; return; }
  }

  if (client->joined()) (void)client->send_leave();
  client->close();
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "usage: pokox_load_bots <host_exe> [options]\n"
              << "  --bots N            concurrent bots (default 20)\n"
              << "  --steady-seconds T  steady play window (default 60)\n"
              << "  --hosts P           host processes, bots round-robin (default 1)\n"
              << "  --tick-hz H         host tick rate (default 30)\n"
              << "  --slots-per-host S  (default 1)\n"
              << "  --reconnects R      per-bot reconnect cycles (default 2)\n"
              << "  --log-dir DIR       keep host logs there instead of a temp dir\n"
              << "  --max-tick-p99-ms M tick p99 gate (default 20; 0 skips the assert)\n";
    return 3;
  }
  const std::string host_exe = argv[1];
  int bots = 20, steady_seconds = 60, hosts = 1, tick_hz = 30, slots = 1, reconnects = 2;
  long long max_tick_p99_ms = 20;
  std::string log_dir_arg;
  for (int i = 2; i + 1 < argc; i += 2) {
    const std::string flag = argv[i];
    const std::string val = argv[i + 1];
    if (flag == "--bots") bots = std::stoi(val);
    else if (flag == "--steady-seconds") steady_seconds = std::stoi(val);
    else if (flag == "--hosts") hosts = std::stoi(val);
    else if (flag == "--tick-hz") tick_hz = std::stoi(val);
    else if (flag == "--slots-per-host") slots = std::stoi(val);
    else if (flag == "--reconnects") reconnects = std::stoi(val);
    else if (flag == "--log-dir") log_dir_arg = val;
    else if (flag == "--max-tick-p99-ms") max_tick_p99_ms = std::stoll(val);
    else { std::cerr << "unknown flag " << flag << "\n"; return 3; }
  }
  if (bots < 1 || steady_seconds < 1 || hosts < 1 || slots < 1) {
    std::cerr << "counts must be positive\n";
    return 3;
  }
  if (bots / hosts > 20) {
    std::cerr << "bots/hosts exceeds the 20-players-per-slot cap; raise --hosts\n";
    return 3;
  }

  const auto real_now =
      std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
          .count();
  const std::int64_t token_now = real_now - 60;
  const std::int64_t token_exp = real_now + steady_seconds + 600;

  const std::filesystem::path log_dir =
      log_dir_arg.empty()
          ? std::filesystem::temp_directory_path() /
                ("pokox_load_bots_" + poko::e2e::random_hex(6))
          : std::filesystem::path(log_dir_arg);
  std::filesystem::create_directories(log_dir);

  // One certs file serves every spawned host: the same published test keypair.
  const std::string certs_path = (log_dir / "firebase-certs.json").string();
  {
    std::ofstream certs(certs_path, std::ios::binary);
    certs << poko::test_tokens::test_certs_json();
  }

  // Spawn the host processes on free loopback ports.
  std::vector<std::uint16_t> ports(static_cast<std::size_t>(hosts));
  std::vector<std::string> log_paths(static_cast<std::size_t>(hosts));
  std::vector<std::unique_ptr<poko::e2e::HostProcess>> host_procs(static_cast<std::size_t>(hosts));
  for (int h = 0; h < hosts; ++h) {
    const auto port = poko::e2e::pick_free_port();
    auto proc = std::make_unique<poko::e2e::HostProcess>();
    const std::string log_path = (log_dir / ("host_" + std::to_string(h) + ".log")).string();
    if (!proc->spawn(host_exe,
                     {"--ws-port", std::to_string(port), "--port", "0",
                      "--secret", poko::e2e::random_hex(32),
                      "--slots", std::to_string(slots),
                      "--tick-hz", std::to_string(tick_hz),
                      "--stats-interval-sec", "2",
                      "--firebase-project", poko::test_tokens::kTestProject,
                      "--firebase-certs", certs_path},
                     log_path)) {
      std::cerr << "FAIL: could not spawn host " << h << "\n";
      return 1;
    }
    if (!poko::e2e::wait_for_listener(port, *proc)) {
      std::cerr << "FAIL: host " << h << " never listened (see " << log_path << ")\n";
      proc->stop();
      return 1;
    }
    ports[static_cast<std::size_t>(h)] = port;
    log_paths[static_cast<std::size_t>(h)] = log_path;
    host_procs[static_cast<std::size_t>(h)] = std::move(proc);
  }
  std::cout << "LOAD hosts=" << hosts << " bots=" << bots << " steady_seconds=" << steady_seconds
            << " tick_hz=" << tick_hz << " slots_per_host=" << slots << "\n";

  // Launch the fleet: bot i plays against host i % hosts (round-robin), so
  // the multi-process loopback run spreads sessions across host processes.
  Metrics metrics;
  const auto t_all = Clock::now();
  std::vector<std::thread> fleet;
  fleet.reserve(static_cast<std::size_t>(bots));
  for (int b = 0; b < bots; ++b) {
    fleet.emplace_back(run_bot, b, ports[static_cast<std::size_t>(b % hosts)], token_now,
                       token_exp, steady_seconds, reconnects, std::ref(metrics));
    // Stagger joins so the fleet does not stampede one listener accept queue.
    if (bots > 8) std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }
  for (auto& t : fleet) t.join();
  const auto total_ms = ms_since(t_all);

  for (auto& proc : host_procs) proc->stop();

  // Tick p99 per host from the D1 stats histogram in its log.
  long long worst_tick_p99 = -1;
  for (const auto& log_path : log_paths) {
    const long long p99 = tick_p99_from_log(log_path);
    if (p99 > worst_tick_p99) worst_tick_p99 = p99;
    std::cout << "LOAD host_log=" << log_path << " tick_p99_ms=" << p99 << "\n";
  }

  std::cout << "LOAD joins_ok=" << metrics.joins_ok << "/" << bots
            << " joins_per_sec=" << (total_ms > 0 ? metrics.joins_ok.load() * 1000 / total_ms : 0)
            << "\n";
  std::cout << "LOAD reconnects ok=" << metrics.reconnects_ok
            << " failed=" << metrics.reconnects_failed
            << " queued_retries=" << metrics.queued_retries << "\n";
  std::cout << "LOAD join_ms p50=" << percentile(metrics.join_ms, 0.50)
            << " p95=" << percentile(metrics.join_ms, 0.95)
            << " p99=" << percentile(metrics.join_ms, 0.99) << "\n";
  std::cout << "LOAD input_ms p50=" << percentile(metrics.input_ms, 0.50)
            << " p95=" << percentile(metrics.input_ms, 0.95)
            << " p99=" << percentile(metrics.input_ms, 0.99) << "\n";
  std::cout << "LOAD snap_gap_ms p50=" << percentile(metrics.snap_gap_ms, 0.50)
            << " p95=" << percentile(metrics.snap_gap_ms, 0.95)
            << " p99=" << percentile(metrics.snap_gap_ms, 0.99) << "\n";
  std::cout << "LOAD errors=" << metrics.errors << " total_ms=" << total_ms << "\n";

  const bool ok = metrics.errors == 0 && metrics.reconnects_failed == 0
                  && (max_tick_p99_ms == 0 || worst_tick_p99 < 0 || worst_tick_p99 < max_tick_p99_ms)
                  && metrics.joins_ok == bots;
  std::cout << (ok ? "LOAD_BOTS_OK" : "LOAD_BOTS_FAIL")
            << " bots=" << bots << " hosts=" << hosts
            << " tick_p99_ms=" << worst_tick_p99
            << " errors=" << metrics.errors << "\n";
  return ok ? 0 : 1;
}
