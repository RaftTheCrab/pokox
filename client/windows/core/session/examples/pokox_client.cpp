#include "poko/client/client_app.hpp"
#include "poko/client/control/http_control_client.hpp"
#include "poko/client/control/launch_intent.hpp"
#include "poko/client/net/game_transport.hpp"
#include "poko/client/net/launch_ticket_wire.hpp"
#include "poko/render/mesh_batcher.hpp"
#include "poko/render/pkui_pass.hpp"
#include "poko/resource/audio_mixer.hpp"
#include "poko/studio/ui_binary.hpp"
#include "poko/studio/ui_document.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::uint64_t now_epoch_s() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
}

std::string load_text_file(const char* path) {
  std::ifstream in(path);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

}  // namespace

int main(int argc, char** argv) {
  std::string control_host = "127.0.0.1";
  std::uint16_t control_port = 8787;
  std::string handle = "PlayerOne";
  bool offline = false;
  int ticks = 5;
  // OD-2 D1: Firebase credentials for the online bootstrap (Identity Toolkit
  // REST flow, the portal's pattern). Env mirrors follow the --secret pattern.
  // --fb-token is the test hook: a pre-obtained ID token (the e2e mints one
  // from the repo's published test keypair) skips the REST exchange.
  std::string fb_api_key;
  std::string fb_email;
  std::string fb_password;
  std::string fb_token;
  // OD-3 D3: the portal's deep link (pokox://play/{word}?handle=...) and the
  // staging ticket secret that enables local MAC verification of the
  // exchanged ticket. A production client holds no ticket secret — the host
  // re-validates at JOIN — so the secret is a test hook, like --fb-token.
  std::string play_link;
  std::string ticket_secret;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    const auto next = [&]() -> std::string {
      return i + 1 < argc ? std::string(argv[++i]) : std::string();
    };
    if (arg == "--control-host") control_host = next();
    else if (arg == "--control-port") control_port = static_cast<std::uint16_t>(std::strtoul(next().c_str(), nullptr, 10));
    else if (arg == "--handle") handle = next();
    else if (arg == "--offline") offline = true;
    else if (arg == "--ticks") ticks = std::atoi(next().c_str());
    else if (arg == "--fb-api-key") fb_api_key = next();
    else if (arg == "--fb-email") fb_email = next();
    else if (arg == "--fb-password") fb_password = next();
    else if (arg == "--fb-token") fb_token = next();
    else if (arg == "--play-link") play_link = next();
    else if (arg == "--ticket-secret") ticket_secret = next();
  }
#ifdef _MSC_VER
  auto dupenv = [](const char* name) {
    char* v = nullptr; std::size_t len = 0;
    _dupenv_s(&v, &len, name);
    std::string out = v ? v : "";
    std::free(v);
    return out;
  };
#else
  auto dupenv = [](const char* name) {
    const char* v = std::getenv(name);
    return std::string(v ? v : "");
  };
#endif
  if (fb_token.empty()) fb_token = dupenv("POKOX_TEST_FB_TOKEN");
  if (fb_api_key.empty()) fb_api_key = dupenv("POKO_FIREBASE_API_KEY");
  if (fb_email.empty()) fb_email = dupenv("POKO_FB_EMAIL");
  if (fb_password.empty()) fb_password = dupenv("POKO_FB_PASSWORD");

  // 1. Initialize ClientApp (Auth + Catalog + Cache)
  poko::client::ClientApp app(/*client_build=*/10);

  // 2. Load PKUI HUD from disk (compiled to PKUI binary in memory)
  poko::render::PkuiPass hud_pass;
  const std::string hud_json =
      load_text_file("client/windows/ui/views/game_viewport/hud.ui.json");
  if (!hud_json.empty()) {
    const auto parsed = poko::studio::parse_ui_document(hud_json);
    if (parsed.ok()) {
      const auto blob = poko::studio::compile_document(parsed.document.root);
      (void)hud_pass.load_pkui(blob.bytes);
      (void)hud_pass.set_viewport(1280.0, 720.0);
    }
  }

  // 3. Initialize AudioMixer + MeshBatcher
  poko::resource::AudioMixer mixer(poko::resource::kMaxVoicesWindows);
  std::vector<float> startup_tone(480, 0.25f);
  (void)mixer.play({.clip_id = 1,
                    .bus = poko::resource::AudioBus::ui,
                    .gain = 0.5f,
                    .fade_in_frames = 16,
                    .mono_pcm_48k = startup_tone});

  if (offline) {
    if (!app.auth().sign_in_guest(handle)) {
      std::cerr << "guest sign-in failed\n";
      return 1;
    }
    std::cout << "POKOX_CLIENT_OK mode=offline handle=" << handle
              << " hud=" << (hud_pass.has_document() ? "pkui" : "none") << "\n";
    return 0;
  }

  // 4. Online flow: Auth -> Catalog -> Matchmake -> GameTransport -> Tick loop.
  // OD-2 D1: sign-in presents a verified Firebase ID token — obtained via the
  // Identity Toolkit REST flow (the portal's pattern) from --fb-email/--fb-password
  // and the public web API key. The bare-handle mint is gone.
  poko::client::control::HttpControlClient ctrl(control_host, control_port);
  poko::client::control::AuthSessionInfo auth;
  std::string err;
  if (!fb_token.empty()) {
    // Test hook: a pre-obtained token (e2e / portal handoff).
    if (!ctrl.sign_in_with_token(fb_token, handle, auth, &err)) {
      std::cerr << "sign_in failed: " << err << "\n";
      return 2;
    }
  } else if (!fb_api_key.empty() && !fb_email.empty() && !fb_password.empty()) {
    const poko::client::control::FirebaseCredentials creds{fb_api_key, fb_email, fb_password};
    if (!ctrl.sign_in(creds, handle, auth, &err)) {
      std::cerr << "sign_in failed: " << err << "\n";
      return 2;
    }
  } else {
    std::cerr << "online sign-in needs --fb-api-key/--fb-email/--fb-password (or env mirrors); "
                 "the bare-handle path is gone (OD-2 D1)\n";
    return 2;
  }
  (void)app.auth().sign_in_token(auth.user_id, auth.handle, "win-local",
                                 auth.session_token, poko::client::TrustLevel::device,
                                 auth.expires_at);
  app.set_connection(poko::client::ConnectionStatus::connected);

  // OD-3 D3: parse the portal's deep link when one was handed in — the OS
  // opens pokox:// URIs with this binary; --play-link mirrors that handoff.
  poko::client::control::LaunchIntent intent;
  bool has_link = false;
  if (!play_link.empty()) {
    const auto parsed = poko::client::control::parse_poko_play_link(play_link);
    if (!parsed) {
      std::cerr << "invalid play link: " << play_link << "\n";
      return 6;
    }
    intent = *parsed;
    has_link = true;
  }

  poko::client::control::MatchmakeSlotInfo slot;
  std::string joined_game;
  poko::client::net::GameTransport transport;
  if (has_link && intent.has_handle()) {
    // Handle launch: the handle already binds the session to the game the
    // player clicked — the games[0] catalog pick is skipped entirely.
    if (!ctrl.exchange_launch_ticket(intent.handle, intent.word, fb_token, slot, &err)) {
      const char* friendly = poko::client::control::exchange_failure_message(err);
      std::cerr << "launch failed: " << (friendly ? friendly : err) << "\n";
      return 4;
    }
    joined_game = slot.game_id;

    if (!ticket_secret.empty()) {
      poko::client::LaunchTicket ticket;
      if (!poko::client::net::launch_ticket_from_slot(slot, ticket)) {
        std::cerr << "launch failed: malformed ticket from exchange\n";
        return 4;
      }
      const std::vector<std::uint8_t> key(ticket_secret.begin(), ticket_secret.end());
      std::string verr;
      if (!transport.verify_launch_ticket(ticket, slot.game_id, now_epoch_s(), key, &verr)) {
        std::cerr << "launch failed: ticket rejected: " << verr << "\n";
        return 4;
      }
    }
  } else {
    // Legacy path preserved: catalog, then the first row.
    std::vector<poko::client::control::CatalogGameInfo> games;
    if (!ctrl.fetch_catalog(games, &err) || games.empty()) {
      std::cerr << "fetch_catalog failed: " << err << "\n";
      return 3;
    }

    if (!ctrl.matchmake(games[0].game_id, games[0].word_key, fb_token, slot, &err)) {
      std::cerr << "matchmake failed: " << err << "\n";
      return 4;
    }
    joined_game = games[0].game_id;
  }

  poko::client::net::TransportEndpoint ep;
  ep.host = slot.host_addr;
  ep.udp_port = slot.udp_port;
  ep.ws_port = slot.ws_port;
  if (!transport.connect_and_join(ep, fb_token, "client_req_1", 4000)) {
    std::cerr << "connect_and_join failed: " << transport.status().last_error << "\n";
    return 5;
  }

  std::vector<float> audio_out(256, 0.0f);
  poko::render::PkuiFrameMesh ui_mesh;
  poko::render::MeshBatchOutput scene_batches;
  std::vector<poko::render::RenderMeshItem> scene_items = {
      {.mesh_id = 1, .material_id = 1, .center = {0, 0, 5}, .bounding_radius = 1.0f},
  };

  for (int t = 0; t < ticks; ++t) {
    (void)transport.send_input(1, t + 1, 1000);
    (void)transport.poll_snapshot(10);
    mixer.mix(audio_out);
    if (hud_pass.has_document()) (void)hud_pass.build_frame(ui_mesh);
    poko::render::build_instanced_mesh_batches(scene_items, {}, scene_batches);
  }

  const auto session_id = transport.status().session_id;
  transport.disconnect();

  std::cout << "POKOX_CLIENT_OK mode=online game=" << joined_game
            << " session=" << session_id
            << " ui_verts=" << ui_mesh.vertices.size()
            << " batches=" << scene_batches.batches.size()
            << " now=" << now_epoch_s() << "\n";
  return 0;
}
