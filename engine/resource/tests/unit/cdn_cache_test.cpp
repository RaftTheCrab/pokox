// AST-08 acceptance: shared CID stored once; a game update touches only
// changed chunks; GC-eligible objects are tracked correctly.
#include "poko/resource/cdn_cache.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using namespace poko::resource;

std::string cid(unsigned n) {
  std::string out(64, '0');
  for (int i = 63; i >= 56; --i, n >>= 4)
    out[static_cast<std::size_t>(i)] = "0123456789abcdef"[n & 0xfu];
  return out;
}
}  // namespace

int main() {
  // --- CDN constants are fixed and correct ------------------------------
  {
    CHECK(kCdnCacheControl == "immutable, max-age=31536000");
    CHECK(cdn_object_uri(cid(1)).starts_with("r2://poko-games/"));
    CHECK(cdn_object_uri(cid(1)).ends_with(cid(1)));
    CHECK(cdn_public_url(cid(1)).starts_with("https://cdn.poko.gg/"));
    CHECK(cdn_object_uri("bad").empty());
    CHECK(cdn_public_url("bad").empty());
  }

  // --- ACCEPTANCE: shared CID is stored once ----------------------------
  {
    CdnLedger ledger;
    ledger.register_game("game-a");
    ledger.register_game("game-b");

    // A shared font subset, added first by game-a.
    const AddObjectResult a1 = ledger.add_object("game-a", cid(1), 300 << 10);
    CHECK(a1.ok() && !a1.already_stored);
    // Same CID from game-b: same R2 object, just a ref-count bump.
    const AddObjectResult a2 = ledger.add_object("game-b", cid(1), 300 << 10);
    CHECK(a2.ok() && a2.already_stored);

    CHECK(ledger.stats().total_objects == 1);
    CHECK(ledger.stats().deduped_bytes == (300u << 10));
    const CdnObject* obj = ledger.find_object(cid(1));
    CHECK(obj != nullptr && obj->reference_count() == 2);
    CHECK(!obj->gc_eligible());

    // game-a's own private chunk.
    CHECK(ledger.add_object("game-a", cid(2), 1 << 20).ok());
    CHECK(ledger.stats().total_objects == 2);
    CHECK(ledger.stats().total_bytes == (300u << 10) + (1u << 20));
  }

  // --- A game update touches only changed chunks ------------------------
  {
    CdnLedger ledger;
    ledger.register_game("game-a");
    CHECK(ledger.add_object("game-a", cid(10), 500).ok()); // kept
    CHECK(ledger.add_object("game-a", cid(11), 600).ok()); // kept
    CHECK(ledger.add_object("game-a", cid(12), 700).ok()); // removed

    const std::vector<std::string> prev = {cid(10), cid(11), cid(12)};
    const std::vector<std::string> upd  = {cid(10), cid(11), cid(13)};
    const ManifestDelta delta = ledger.manifest_delta(prev, upd);
    CHECK(delta.to_put.size() == 1 && delta.to_put[0] == cid(13));
    CHECK(delta.kept.size() == 2);
    CHECK(delta.released.size() == 1 && delta.released[0] == cid(12));
  }

  // --- Removing a game makes its unique CIDs GC-eligible ---------------
  {
    CdnLedger ledger;
    ledger.register_game("game-a");
    ledger.register_game("game-b");
    CHECK(ledger.add_object("game-a", cid(20), 1000).ok());
    CHECK(ledger.add_object("game-b", cid(20), 1000).ok()); // shared
    CHECK(ledger.add_object("game-a", cid(21), 2000).ok()); // game-a only

    CHECK(ledger.stats().gc_eligible == 0);
    CHECK(ledger.remove_game("game-a") == CdnError::none);
    // cid(20) still referenced by game-b; cid(21) now orphaned.
    CHECK(ledger.stats().gc_eligible == 1);
    CHECK(ledger.stats().gc_eligible_bytes == 2000);
    CHECK(ledger.find_object(cid(20))->reference_count() == 1);
    CHECK(ledger.find_object(cid(21))->gc_eligible());
    CHECK(ledger.stats().total_objects == 2); // not yet deleted
  }

  // --- Objects are immutable: same cid, different size is a hard error --
  {
    CdnLedger ledger;
    ledger.register_game("game-a");
    ledger.register_game("game-b");
    CHECK(ledger.add_object("game-a", cid(30), 5000).ok());
    CHECK(ledger.add_object("game-b", cid(30), 9999).error == CdnError::conflicting_object);
    CHECK(ledger.find_object(cid(30))->size == 5000);
  }

  // --- Basic rejections -------------------------------------------------
  {
    CdnLedger ledger;
    ledger.register_game("game-a");
    CHECK(ledger.add_object("game-a", "tooshort", 10).error == CdnError::invalid_cid);
    CHECK(ledger.add_object("game-a", cid(40), 0).error == CdnError::invalid_size);
    CHECK(ledger.add_object("ghost", cid(40), 10).error == CdnError::unknown_game);
    CHECK(ledger.remove_game("ghost") == CdnError::unknown_game);
  }

  // --- manifest_delta with no changes -----------------------------------
  {
    CdnLedger ledger;
    const std::vector<std::string> same = {cid(50), cid(51)};
    const ManifestDelta delta = ledger.manifest_delta(same, same);
    CHECK(delta.to_put.empty() && delta.released.empty() && delta.kept.size() == 2);
  }

  if (failures) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("AST-08 CDN caching: shared CID stored once passed");
  return 0;
}
