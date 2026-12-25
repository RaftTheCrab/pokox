// PUB-05: the release registry and its version pointer. A game's releases are
// words, ordered by an append-only `position`; the row at the highest
// published position is the latest, and the game's live word is the pointer
// every client, the matchmaker and Studio resolve against. Publishing assigns
// the next position, writes the release and moves the pointer together;
// rollback moves the pointer to an earlier word and deletes nothing. Equal
// inputs always produce equal state: no clocks, no randomness, and every
// timestamp is caller-supplied.
//
// This module owns the registry semantics locally; the D1 database and the
// Worker that serves it are infrastructure, and
// backend/storage/d1/schema/0002_release_registry.sql mirrors the tables and
// constraints it enforces. Word policy (charset, 3-24 chars, reservations,
// the first-release exception) is VER-02's and the WordKey derivation is
// VER-03's: both arrive here as already-validated input, so unchecked here
// means only the structural bounds the manifest format itself needs. Game
// suspension is a later task; every game this module registers is active.
//
// PUB-07 extends the registry with update routing data: each release records
// the minimum client build position that can run it, and a release that
// changes the saved-state schema records a migration step from its previous
// word (transform object plus added/removed fields) so a client can walk from
// an older word to the new one.
//
// PUB-08 adds rollback across schema changes: a release may also declare a
// reverse transform, and rollback only moves the pointer after every
// schema-changing hop between the target and the live word has a validated
// reverse step (or declared no state change at all). The move, a bump of the
// live generation and one append-only audit event happen together.
//
// PUB-10 adds takedown: a game can be taken down once, after which routing
// resolves nothing for it and publish and rollback are refused, while every
// release, the history and the audit trail stay readable and untouched. The
// takedown records the player-facing reason code, the audit detail and actor,
// and the refund rule (spec 09: last price minus 15%, treasury -> player) that
// the exchange applies; the ledger itself is never written here.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "poko/publishing/takedown.hpp"

namespace poko::publishing {

enum class RegistryError : std::uint8_t {
  none,                   // accepted
  invalid_game,           // empty game id, developer id or salt
  unknown_game,           // no such game_id
  duplicate_game,         // game_id already registered
  empty_word,             // the word is empty
  word_too_long,          // over 96 bytes, wider than any 24-code-point word
  duplicate_word,         // the word already names a release of this game
  duplicate_word_key,     // the WordKey already names a release of this game
  invalid_word_key,       // not 32 lowercase hex characters (128-bit WordKey)
  invalid_cid,            // cid or hash not 64 lowercase hex characters
  invalid_signature,      // a signature is empty or not lowercase hex
  invalid_revision,       // the revision byte exceeds the FIX F7 cap of 3
  previous_word_mismatch, // not the live word, or not empty on the first release
  unknown_word,           // rollback target is not a release of this game
  not_earlier,            // rollback target is at or above the live position
  no_release,             // the game has no published release
  manifest_encode_failed, // canonical CBOR encoding or hashing failed
  invalid_migration,      // a schema change without a transform, or on a first release
  missing_reverse_migration,     // a rollback hop declared no reverse step
  unvalidated_reverse_migration, // a rollback hop's reverse step is not validated
  taken_down,                    // the game was taken down; nothing resolves for it
};

// Short lowercase snake_case name for every enumerator; "unknown" for a value
// outside the enum (never an empty view).
[[nodiscard]] std::string_view name(RegistryError error);

// One plain-language sentence per error; empty for `none`.
[[nodiscard]] std::string_view studio_explanation(RegistryError error);

inline constexpr std::uint8_t kMaxRevision = 3;

// The release manifest, stored as canonical CBOR (docs/plan/08's field list
// plus the game id, so bytes in the shared content store carry their game, and
// the FIX F7 revision byte).
struct ReleaseManifest {
  std::string game_id;
  std::string word;
  std::uint64_t position{0};
  std::string word_key;
  std::string pkx_cid;
  std::string pkb_hash;
  std::string source_cid;
  std::string developer_sig;
  std::string registry_sig;
  std::uint32_t caps{0};
  std::uint64_t limits{0};
  std::uint64_t published_at{0};
  std::string previous_word;
  std::string migration_chain_hash;
  std::uint8_t revision{0};
};

// Canonical encoding (RFC 8949 §4.2.1 via poko_cbor); empty on encode failure,
// which a flat manifest with in-memory strings cannot produce in practice.
[[nodiscard]] std::vector<std::uint8_t> encode_manifest(const ReleaseManifest& manifest);

// SHA-256, as lowercase hex, of the canonical manifest bytes: the
// releases.manifest_cid a publish stores after writing the bytes to the PUB-04
// content store. Empty when the encoding failed.
[[nodiscard]] std::string manifest_cid(const ReleaseManifest& manifest);

struct GameRecord {
  std::string game_id;
  std::string developer_id;
  std::vector<std::uint8_t> salt;
  std::string live_word;          // empty until the first release
  std::uint64_t live_position{0}; // 0 until the first release
  // Bumped on every pointer move (publish and rollback): the registry-side
  // cache invalidation signal the VER-08 KV cache keys its live entry on.
  std::uint64_t live_generation{0};
  std::uint64_t created_at{0};
  // PUB-10: set once by take_down and never cleared; a taken-down game
  // resolves nothing and accepts no publish or rollback.
  bool taken_down{false};
};

struct ReleaseRecord {
  std::uint64_t release_id{0};
  std::string game_id;
  std::string word;
  std::string word_key;
  std::uint64_t position{0};
  std::string manifest_cid;
  std::string pkb_hash;
  std::string previous_word; // empty on the first release
  std::uint64_t published_at{0};
  std::uint8_t revision{0};
  // The minimum client build position that can run this release. Registry
  // metadata, not part of the signed manifest: routing is decided server-side.
  std::uint64_t min_client_pos{0};
  // True when the release declares a state-schema change and so must carry a
  // migration step from previous_word; false is the explicit noStateChange.
  bool declares_migration{false};
};

struct PublishRequest {
  std::string word;
  std::string word_key;
  std::string pkx_cid;
  std::string pkb_hash;
  std::string source_cid;
  std::string developer_sig;
  std::string registry_sig;
  std::string previous_word; // empty on the first release, else the live word
  std::uint32_t caps{0};
  std::uint64_t limits{0};
  std::uint64_t published_at{0};
  std::string migration_chain_hash; // empty when the schema did not change
  std::uint8_t revision{0};
  std::uint64_t min_client_pos{0};
  // Declared state-schema change: the transform object that migrates saved
  // state from previous_word, the fields it adds and removes, and whether the
  // transform has been validated (VER-07's field graph check). A change needs
  // a previous word to migrate from; the first release cannot declare one.
  std::string transform_cid;
  std::vector<std::string> added_fields;
  std::vector<std::string> removed_fields;
  bool migration_validated{false};
  // The reverse transform: saved state at this word becomes state at
  // previous_word by applying reverse_transform_cid. Optional at publish; a
  // schema-changing release without one simply cannot be rolled back across.
  // Declaring a reverse without a forward change is invalid_migration.
  std::string reverse_transform_cid;
  bool reverse_migration_validated{false};
};

struct PublishResult {
  RegistryError error{RegistryError::none};
  ReleaseRecord release;
  std::vector<std::uint8_t> manifest_bytes; // what manifest_cid names

  [[nodiscard]] bool ok() const { return error == RegistryError::none; }
};

struct Resolved {
  RegistryError error{RegistryError::none};
  ReleaseRecord release;

  [[nodiscard]] bool ok() const { return error == RegistryError::none; }
};

enum class MigrationError : std::uint8_t {
  none,                  // the path resolved
  unknown_game,          // no such game_id
  unknown_word,          // from or to is not a release of the game
  no_migration_path,     // from is not before to on the release chain
  missing_migration,     // a schema-changing hop has no recorded step
  unvalidated_migration, // a recorded step has not been validated yet
  no_reverse_path,       // from is not after to on the release chain
  missing_reverse_migration,     // a schema-changing hop declared no reverse step
  unvalidated_reverse_migration, // a recorded reverse step is not validated
};

// One recorded migration: saved state at from_word becomes state at to_word by
// applying the transform object named by transform_cid.
struct MigrationStep {
  std::string game_id;
  std::string from_word;
  std::string to_word;
  std::string transform_cid;
  std::vector<std::string> added_fields;
  std::vector<std::string> removed_fields;
  bool validated{false};
  // The reverse transform, to_word back to from_word; empty when the release
  // declared none. The reverse field graph is implied: fields added going
  // forward are the ones the reverse transform removes.
  std::string reverse_transform_cid;
  bool reverse_validated{false};
};

struct MigrationPath {
  MigrationError error{MigrationError::none};
  std::vector<MigrationStep> steps; // application order

  [[nodiscard]] bool ok() const { return error == MigrationError::none; }
};

// A rollback request: the earlier word to move the pointer to, plus the
// caller-supplied audit fields every rollback records.
struct RollbackRequest {
  std::string to_word;
  std::string actor_id; // developer or moderator who ordered the rollback
  std::string reason;   // free-form audit note
  std::uint64_t rolled_back_at{0};
};

struct RollbackResult {
  RegistryError error{RegistryError::none};
  ReleaseRecord from_release; // what the live pointer named before
  ReleaseRecord to_release;   // what it names after, on success
  std::vector<MigrationStep> reverse_steps; // live -> target, application order

  [[nodiscard]] bool ok() const { return error == RegistryError::none; }
};

// One append-only audit row. sequence is assigned in order; there is no update
// or delete path (MOD-02 extends this into the exported audit trail).
struct AuditEvent {
  std::uint64_t sequence{0};
  std::string game_id;
  std::string action; // "rollback"
  std::string from_word;
  std::string to_word;
  std::string actor_id;
  std::string reason;
  std::uint64_t at{0};
};

[[nodiscard]] std::string_view name(MigrationError error);

// One plain-language sentence per error; empty for `none`.
[[nodiscard]] std::string_view studio_explanation(MigrationError error);

class ReleaseRegistry {
 public:
  // Creates the game row. The salt is kept for VER-03's WordKey derivation.
  RegistryError register_game(std::string game_id, std::string developer_id,
                              std::vector<std::uint8_t> salt,
                              std::uint64_t created_at);

  // Validates the request against the registry, assigns the next position,
  // writes the release and moves the live pointer — one transaction, so the
  // pointer never names a release that was not written.
  PublishResult publish(std::string_view game_id, const PublishRequest& request);

  // The release the live pointer names; no_release before the first publish.
  [[nodiscard]] Resolved resolve_live(std::string_view game_id) const;

  // The highest-positioned published release, which stays put when rollback
  // moves the live pointer down.
  [[nodiscard]] Resolved resolve_latest(std::string_view game_id) const;

  // Moves the live pointer to an earlier published word after every
  // schema-changing hop between the two has a validated reverse migration; a
  // release that declared no state change needs none. The pointer move, the
  // live generation bump and one audit event are one transaction: a rejection
  // leaves all three untouched.
  [[nodiscard]] RollbackResult rollback(std::string_view game_id,
                                        const RollbackRequest& request);

  // The simple rollback for callers with no audit actor: same checks, and the
  // audit event carries an empty actor and reason.
  RegistryError rollback(std::string_view game_id, std::string_view to_word);

  // PUB-10: takes the game down. The first accepted request flips the game to
  // taken_down — routing resolves nothing for it and publish and rollback are
  // refused from then on — and appends one audit event; releases, history and
  // the rest of the audit trail stay untouched. A second request returns
  // already_taken_down. The record carries the refund rule (spec 09); posting
  // the refunds is the exchange's job, never the registry's.
  [[nodiscard]] TakeDownResult take_down(std::string_view game_id,
                                         const TakeDownRequest& request);

  // The stored takedown, or nullopt for a game that was never taken down.
  [[nodiscard]] std::optional<TakedownRecord> takedown(
      std::string_view game_id) const;

  [[nodiscard]] std::optional<GameRecord> game(std::string_view game_id) const;

  // Releases in position order; empty for an unknown game.
  [[nodiscard]] std::vector<ReleaseRecord> history(std::string_view game_id) const;

  // The recorded step from one word to the next, if the release declared one.
  [[nodiscard]] std::optional<MigrationStep> migration_step(
      std::string_view game_id, std::string_view from_word,
      std::string_view to_word) const;

  // The steps that migrate saved state from from_word forward to to_word.
  // Every schema-changing hop needs a validated step; a release that declared
  // no change is the explicit noStateChange and contributes nothing.
  [[nodiscard]] MigrationPath migration_path(std::string_view game_id,
                                             std::string_view from_word,
                                             std::string_view to_word) const;

  // The steps that migrate saved state backward from from_word to an earlier
  // to_word, newest hop first. A release that declared no change contributes
  // nothing; a release that declared one needs a validated reverse step.
  [[nodiscard]] MigrationPath reverse_migration_path(std::string_view game_id,
                                                     std::string_view from_word,
                                                     std::string_view to_word) const;

  // Every rollback recorded for the game, in sequence order; empty for an
  // unknown game.
  [[nodiscard]] std::vector<AuditEvent> audit_log(std::string_view game_id) const;

 private:
  struct Game {
    GameRecord record;
    std::vector<ReleaseRecord> releases; // position order, append only
    std::unordered_map<std::string, std::size_t> by_word;
    std::unordered_map<std::string, std::size_t> by_word_key;
    std::map<std::pair<std::string, std::string>, MigrationStep> migrations;
    std::vector<AuditEvent> audit; // append only, sequence order
    TakedownRecord takedown;       // meaningful once record.taken_down is set
  };

  std::unordered_map<std::string, Game> games_;
  std::uint64_t next_release_id_{1};
  std::uint64_t next_audit_sequence_{1};
};

}  // namespace poko::publishing
