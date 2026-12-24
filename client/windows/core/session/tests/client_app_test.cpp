#include "poko/client/client_app.hpp"

#include <cstdio>

namespace {
int g_failures = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);      \
      ++g_failures;                                                     \
    }                                                                   \
  } while (false)
}  // namespace

int main() {
  using namespace poko::client;

  ClientApp app(/*client_build=*/10);
  const std::string wk = "0123456789abcdef0123456789abcdef";
  const std::string cid(64, 'a');

  // 1. Signed-out launch is refused.
  {
    const auto dec = app.can_launch("poko-arena", 1000);
    CHECK(!dec.allowed);
  }

  // 2. Load catalog snapshot and cache chunks.
  app.register_game_title("poko-arena", "PokoX Arena");
  CatalogSnapshot snap;
  snap.game_id = "poko-arena";
  snap.generation = 1;
  snap.live_word_key = wk;
  snap.versions.push_back(ReleaseManifestRef{
      .word = "publish",
      .word_key = wk,
      .position = 1,
      .revision = 0,
      .min_client = 5,
      .chunk_cids = {cid},
  });
  CHECK(app.apply_catalog(snap) == CatalogError::none);

  // 3. Guest cannot launch before chunks are cached.
  CHECK(app.auth().sign_in_guest("PlayerOne"));
  CHECK(!app.can_launch("poko-arena", 1000).allowed);

  // 4. Caching chunk enables offline single-player launch for guest.
  CHECK(app.cache_chunk(cid, 1024 * 1024, true));
  const auto guest_dec = app.can_launch("poko-arena", 1000);
  CHECK(guest_dec.allowed);
  CHECK(guest_dec.offline_mode);

  const auto lib = app.library_games();
  CHECK(lib.size() == 1);
  CHECK(lib[0].installed);
  CHECK(lib[0].title == "PokoX Arena");

  // 5. Authenticated token sign-in + online connection -> online launch.
  CHECK(app.auth().sign_in_token("u_123", "Mysti", "dev_abc", "tok_xyz",
                                  TrustLevel::device, 2000, 1500));
  app.set_connection(ConnectionStatus::connected);
  const auto online_dec = app.can_launch("poko-arena", 1000);
  CHECK(online_dec.allowed);
  CHECK(!online_dec.offline_mode);

  // 6. Expired session blocks online launch.
  const auto expired_dec = app.can_launch("poko-arena", 2500);
  CHECK(!expired_dec.allowed);

  return g_failures == 0 ? 0 : 1;
}
