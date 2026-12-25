#include "poko/publishing/release_registry.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

#include "poko/foundation/cbor.hpp"

#include <array>
#include <iterator>
#include <span>
#include <utility>

#ifndef NT_SUCCESS
#define NT_SUCCESS(status) (((NTSTATUS)(status)) >= 0)
#endif

namespace poko::publishing {

namespace {

constexpr std::size_t kCidLength = 64;
constexpr std::size_t kWordKeyLength = 32;
constexpr std::size_t kMaxWordBytes = 96;

std::string to_lower_hex(const std::uint8_t* bytes, std::size_t count) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  out.reserve(count * 2);
  for (std::size_t i = 0; i < count; ++i) {
    out.push_back(kDigits[bytes[i] >> 4]);
    out.push_back(kDigits[bytes[i] & 0xF]);
  }
  return out;
}

// BCryptHashData declares its buffer `PUCHAR` but never writes to it.
bool sha256_of(std::span<const std::uint8_t> bytes, std::array<std::uint8_t, 32>& digest) {
  BCRYPT_ALG_HANDLE algorithm = nullptr;
  if (!NT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) {
    return false;
  }
  BCRYPT_HASH_HANDLE hash = nullptr;
  bool ok = NT_SUCCESS(BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0));
  if (ok && !bytes.empty()) {
    ok = NT_SUCCESS(BCryptHashData(
        hash, reinterpret_cast<PUCHAR>(const_cast<std::uint8_t*>(bytes.data())),
        static_cast<ULONG>(bytes.size()), 0));
  }
  if (ok) {
    ok = NT_SUCCESS(BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0));
  }
  if (hash != nullptr) BCryptDestroyHash(hash);
  BCryptCloseAlgorithmProvider(algorithm, 0);
  return ok;
}

bool is_lower_hex(std::string_view text) {
  for (const char c : text) {
    const bool digit = c >= '0' && c <= '9';
    const bool letter = c >= 'a' && c <= 'f';
    if (!digit && !letter) return false;
  }
  return true;
}

bool is_lower_hex_exact(std::string_view text, std::size_t length) {
  return text.size() == length && is_lower_hex(text);
}

bool is_hex_signature(std::string_view text) {
  return !text.empty() && text.size() % 2 == 0 && is_lower_hex(text);
}

cbor::Value text_value(std::string_view text) {
  cbor::Value value;
  value.type = cbor::Type::text;
  value.string = std::string(text);
  return value;
}

cbor::Value uint_value(std::uint64_t number) {
  cbor::Value value;
  value.type = cbor::Type::uint;
  value.u = number;
  return value;
}

void put(cbor::Value& map, const char* key, cbor::Value value) {
  map.entries.push_back(cbor::Member{text_value(key), std::move(value)});
}

}  // namespace

std::string_view name(RegistryError error) {
  static constexpr std::string_view kNames[] = {
      "none",           "invalid_game",      "unknown_game",   "duplicate_game",
      "empty_word",     "word_too_long",     "duplicate_word", "duplicate_word_key",
      "invalid_word_key", "invalid_cid",     "invalid_signature", "invalid_revision",
      "previous_word_mismatch", "unknown_word", "not_earlier", "no_release",
      "manifest_encode_failed", "invalid_migration", "missing_reverse_migration",
      "unvalidated_reverse_migration", "taken_down",
  };
  const auto index = static_cast<std::size_t>(error);
  if (index >= std::size(kNames)) return "unknown";
  return kNames[index];
}

std::string_view studio_explanation(RegistryError error) {
  switch (error) {
    case RegistryError::none:
      return {};
    case RegistryError::invalid_game:
      return "The game id, developer id or salt is empty.";
    case RegistryError::unknown_game:
      return "No game is registered under that id.";
    case RegistryError::duplicate_game:
      return "That game id is already registered.";
    case RegistryError::empty_word:
      return "A release needs a word name.";
    case RegistryError::word_too_long:
      return "The word is longer than 96 bytes, beyond the 24-character limit.";
    case RegistryError::duplicate_word:
      return "That word already names a release of this game.";
    case RegistryError::duplicate_word_key:
      return "That WordKey already names a release of this game.";
    case RegistryError::invalid_word_key:
      return "The WordKey must be 32 lowercase hex characters.";
    case RegistryError::invalid_cid:
      return "A content id or hash must be 64 lowercase hex characters.";
    case RegistryError::invalid_signature:
      return "The developer and registry signatures must be non-empty lowercase hex.";
    case RegistryError::invalid_revision:
      return "The revision byte may not exceed 3.";
    case RegistryError::previous_word_mismatch:
      return "The release must name the live word as its previous word, empty on the first release.";
    case RegistryError::unknown_word:
      return "No release of this game has that word.";
    case RegistryError::not_earlier:
      return "Rollback must target a word published before the live one.";
    case RegistryError::no_release:
      return "The game has no published release yet.";
    case RegistryError::manifest_encode_failed:
      return "The manifest could not be encoded.";
    case RegistryError::invalid_migration:
      return "A state-schema change needs a previous word and a transform object; the first release cannot declare one.";
    case RegistryError::missing_reverse_migration:
      return "Rolling back across this release needs a reverse migration, which it did not declare.";
    case RegistryError::unvalidated_reverse_migration:
      return "The reverse migration for this release has not been validated.";
    case RegistryError::taken_down:
      return "This game was taken down; it no longer resolves and accepts no publish or rollback.";
  }
  return "The release was refused for an unknown reason.";
}

std::string_view name(MigrationError error) {
  static constexpr std::string_view kNames[] = {
      "none", "unknown_game", "unknown_word", "no_migration_path",
      "missing_migration", "unvalidated_migration", "no_reverse_path",
      "missing_reverse_migration", "unvalidated_reverse_migration",
  };
  const auto index = static_cast<std::size_t>(error);
  if (index >= std::size(kNames)) return "unknown";
  return kNames[index];
}

std::string_view studio_explanation(MigrationError error) {
  switch (error) {
    case MigrationError::none:
      return {};
    case MigrationError::unknown_game:
      return "No game is registered under that id.";
    case MigrationError::unknown_word:
      return "One of the words is not a release of this game.";
    case MigrationError::no_migration_path:
      return "Saved state can only migrate forward along the release chain.";
    case MigrationError::missing_migration:
      return "A release on the path changed the state schema without a recorded migration.";
    case MigrationError::unvalidated_migration:
      return "A migration on the path has not been validated yet.";
    case MigrationError::no_reverse_path:
      return "A reverse path needs a starting word after the target word.";
    case MigrationError::missing_reverse_migration:
      return "This release declared no reverse migration for its schema change.";
    case MigrationError::unvalidated_reverse_migration:
      return "This release's reverse migration has not been validated.";
  }
  return "The migration path was refused for an unknown reason.";
}

std::vector<std::uint8_t> encode_manifest(const ReleaseManifest& manifest) {
  cbor::Value map;
  map.type = cbor::Type::map;
  put(map, "game", text_value(manifest.game_id));
  put(map, "word", text_value(manifest.word));
  put(map, "position", uint_value(manifest.position));
  put(map, "wordKey", text_value(manifest.word_key));
  put(map, "pkxCid", text_value(manifest.pkx_cid));
  put(map, "pkbHash", text_value(manifest.pkb_hash));
  put(map, "sourceCid", text_value(manifest.source_cid));
  put(map, "developerSig", text_value(manifest.developer_sig));
  put(map, "registrySig", text_value(manifest.registry_sig));
  put(map, "caps", uint_value(manifest.caps));
  put(map, "limits", uint_value(manifest.limits));
  put(map, "publishedAt", uint_value(manifest.published_at));
  put(map, "previousWord", text_value(manifest.previous_word));
  put(map, "migrationChainHash", text_value(manifest.migration_chain_hash));
  put(map, "revision", uint_value(manifest.revision));
  std::vector<std::uint8_t> bytes;
  if (cbor::encode(map, bytes) != cbor::Error::none) return {};
  return bytes;
}

std::string manifest_cid(const ReleaseManifest& manifest) {
  const std::vector<std::uint8_t> bytes = encode_manifest(manifest);
  if (bytes.empty()) return {};
  std::array<std::uint8_t, 32> digest{};
  if (!sha256_of(bytes, digest)) return {};
  return to_lower_hex(digest.data(), digest.size());
}

RegistryError ReleaseRegistry::register_game(std::string game_id, std::string developer_id,
                                             std::vector<std::uint8_t> salt,
                                             std::uint64_t created_at) {
  if (game_id.empty() || developer_id.empty() || salt.empty()) {
    return RegistryError::invalid_game;
  }
  if (games_.contains(game_id)) return RegistryError::duplicate_game;
  Game game;
  game.record.game_id = std::move(game_id);
  game.record.developer_id = std::move(developer_id);
  game.record.salt = std::move(salt);
  game.record.created_at = created_at;
  games_.emplace(game.record.game_id, std::move(game));
  return RegistryError::none;
}

PublishResult ReleaseRegistry::publish(std::string_view game_id,
                                       const PublishRequest& request) {
  auto reject = [](RegistryError error) {
    PublishResult rejected;
    rejected.error = error;
    return rejected;
  };

  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) return reject(RegistryError::unknown_game);
  Game& game = found->second;
  if (game.record.taken_down) return reject(RegistryError::taken_down);

  if (request.word.empty()) return reject(RegistryError::empty_word);
  if (request.word.size() > kMaxWordBytes) return reject(RegistryError::word_too_long);
  if (!is_lower_hex_exact(request.word_key, kWordKeyLength)) {
    return reject(RegistryError::invalid_word_key);
  }
  if (!is_lower_hex_exact(request.pkx_cid, kCidLength) ||
      !is_lower_hex_exact(request.source_cid, kCidLength) ||
      !is_lower_hex_exact(request.pkb_hash, kCidLength) ||
      (!request.migration_chain_hash.empty() &&
       !is_lower_hex_exact(request.migration_chain_hash, kCidLength))) {
    return reject(RegistryError::invalid_cid);
  }
  if (!is_hex_signature(request.developer_sig) ||
      !is_hex_signature(request.registry_sig)) {
    return reject(RegistryError::invalid_signature);
  }
  if (request.revision > kMaxRevision) return reject(RegistryError::invalid_revision);
  const bool declares_migration = !request.transform_cid.empty() ||
                                  !request.added_fields.empty() ||
                                  !request.removed_fields.empty();
  if (!request.transform_cid.empty() &&
      !is_lower_hex_exact(request.transform_cid, kCidLength)) {
    return reject(RegistryError::invalid_cid);
  }
  if (!request.reverse_transform_cid.empty() &&
      !is_lower_hex_exact(request.reverse_transform_cid, kCidLength)) {
    return reject(RegistryError::invalid_cid);
  }
  if (declares_migration &&
      (request.previous_word.empty() || request.transform_cid.empty())) {
    return reject(RegistryError::invalid_migration);
  }
  // A reverse migration only makes sense on a release that changed the schema,
  // and validation without a transform to validate is a contradiction.
  if (!request.reverse_transform_cid.empty() && !declares_migration) {
    return reject(RegistryError::invalid_migration);
  }
  if (request.reverse_migration_validated &&
      request.reverse_transform_cid.empty()) {
    return reject(RegistryError::invalid_migration);
  }
  const bool is_same_word_hotfix =
      !game.record.live_word.empty() &&
      request.word == game.record.live_word &&
      request.previous_word == game.record.live_word &&
      request.revision > 0;
  if (is_same_word_hotfix) {
    if (declares_migration) return reject(RegistryError::invalid_migration);
    const ReleaseRecord& live_release =
        game.releases[game.by_word.at(game.record.live_word)];
    if (request.revision <= live_release.revision) {
      return reject(RegistryError::duplicate_word);
    }
    if (request.word_key != live_release.word_key) {
      if (game.by_word_key.contains(request.word_key)) {
        return reject(RegistryError::duplicate_word_key);
      }
      return reject(RegistryError::duplicate_word);
    }
  } else {
    if (game.by_word.contains(request.word)) return reject(RegistryError::duplicate_word);
    if (game.by_word_key.contains(request.word_key)) {
      return reject(RegistryError::duplicate_word_key);
    }
    if (game.record.live_word != request.previous_word) {
      return reject(RegistryError::previous_word_mismatch);
    }
  }

  ReleaseManifest manifest;
  manifest.game_id = std::string(game_id);
  manifest.word = request.word;
  manifest.position = game.releases.empty() ? 1 : game.releases.back().position + 1;
  manifest.word_key = request.word_key;
  manifest.pkx_cid = request.pkx_cid;
  manifest.pkb_hash = request.pkb_hash;
  manifest.source_cid = request.source_cid;
  manifest.developer_sig = request.developer_sig;
  manifest.registry_sig = request.registry_sig;
  manifest.caps = request.caps;
  manifest.limits = request.limits;
  manifest.published_at = request.published_at;
  manifest.previous_word = request.previous_word;
  manifest.migration_chain_hash = request.migration_chain_hash;
  manifest.revision = request.revision;

  PublishResult result;
  result.manifest_bytes = encode_manifest(manifest);
  const std::string cid = result.manifest_bytes.empty()
                              ? std::string{}
                              : [&] {
                                  std::array<std::uint8_t, 32> digest{};
                                  if (!sha256_of(result.manifest_bytes, digest)) return std::string{};
                                  return to_lower_hex(digest.data(), digest.size());
                                }();
  if (cid.empty()) return reject(RegistryError::manifest_encode_failed);

  ReleaseRecord release;
  release.release_id = next_release_id_++;
  release.game_id = manifest.game_id;
  release.word = manifest.word;
  release.word_key = manifest.word_key;
  release.position = manifest.position;
  release.manifest_cid = cid;
  release.pkb_hash = manifest.pkb_hash;
  release.previous_word = manifest.previous_word;
  release.published_at = manifest.published_at;
  release.revision = manifest.revision;
  release.min_client_pos = request.min_client_pos;
  release.declares_migration = declares_migration;

  // One transaction: index the release, append it, record any migration step,
  // move the pointer and bump its generation before the caller can observe any
  // of them.
  game.by_word.insert_or_assign(release.word, game.releases.size());
  game.by_word_key.insert_or_assign(release.word_key, game.releases.size());
  game.releases.push_back(release);
  if (declares_migration) {
    MigrationStep step;
    step.game_id = release.game_id;
    step.from_word = release.previous_word;
    step.to_word = release.word;
    step.transform_cid = request.transform_cid;
    step.added_fields = request.added_fields;
    step.removed_fields = request.removed_fields;
    step.validated = request.migration_validated;
    step.reverse_transform_cid = request.reverse_transform_cid;
    step.reverse_validated = request.reverse_migration_validated;
    game.migrations.emplace(std::make_pair(step.from_word, step.to_word), step);
  }
  game.record.live_word = release.word;
  game.record.live_position = release.position;
  ++game.record.live_generation;

  result.release = std::move(release);
  return result;
}

Resolved ReleaseRegistry::resolve_live(std::string_view game_id) const {
  Resolved resolved;
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) {
    resolved.error = RegistryError::unknown_game;
    return resolved;
  }
  const Game& game = found->second;
  if (game.record.taken_down) {
    resolved.error = RegistryError::taken_down;
    return resolved;
  }
  if (game.record.live_word.empty()) {
    resolved.error = RegistryError::no_release;
    return resolved;
  }
  resolved.release = game.releases.at(game.by_word.at(game.record.live_word));
  return resolved;
}

Resolved ReleaseRegistry::resolve_latest(std::string_view game_id) const {
  Resolved resolved;
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) {
    resolved.error = RegistryError::unknown_game;
    return resolved;
  }
  const Game& game = found->second;
  if (game.record.taken_down) {
    resolved.error = RegistryError::taken_down;
    return resolved;
  }
  if (game.releases.empty()) {
    resolved.error = RegistryError::no_release;
    return resolved;
  }
  resolved.release = game.releases.back();
  return resolved;
}

RollbackResult ReleaseRegistry::rollback(std::string_view game_id,
                                         const RollbackRequest& request) {
  RollbackResult result;
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) {
    result.error = RegistryError::unknown_game;
    return result;
  }
  Game& game = found->second;
  if (game.record.taken_down) {
    result.error = RegistryError::taken_down;
    return result;
  }
  if (game.record.live_word.empty()) {
    result.error = RegistryError::no_release;
    return result;
  }
  const auto target = game.by_word.find(request.to_word);
  if (target == game.by_word.end()) {
    result.error = RegistryError::unknown_word;
    return result;
  }
  const ReleaseRecord& from =
      game.releases[game.by_word.at(game.record.live_word)];
  const ReleaseRecord& to = game.releases[target->second];
  if (to.position >= game.record.live_position) {
    result.error = RegistryError::not_earlier;
    return result;
  }
  MigrationPath reverse = reverse_migration_path(game_id, from.word, to.word);
  if (reverse.error == MigrationError::missing_reverse_migration) {
    result.error = RegistryError::missing_reverse_migration;
    return result;
  }
  if (reverse.error == MigrationError::unvalidated_reverse_migration) {
    result.error = RegistryError::unvalidated_reverse_migration;
    return result;
  }
  if (!reverse.ok()) {
    // Both words resolved above, so only an impossible registry state lands
    // here; fail closed instead of moving the pointer.
    result.error = RegistryError::unknown_word;
    return result;
  }
  // One transaction: everything above only validated, so a rejection left the
  // pointer, the audit trail and the generation untouched.
  game.record.live_word = to.word;
  game.record.live_position = to.position;
  ++game.record.live_generation;
  AuditEvent event;
  event.sequence = next_audit_sequence_++;
  event.game_id = std::string(game_id);
  event.action = "rollback";
  event.from_word = from.word;
  event.to_word = to.word;
  event.actor_id = request.actor_id;
  event.reason = request.reason;
  event.at = request.rolled_back_at;
  game.audit.push_back(event);
  result.from_release = from;
  result.to_release = to;
  result.reverse_steps = std::move(reverse.steps);
  return result;
}

RegistryError ReleaseRegistry::rollback(std::string_view game_id,
                                        std::string_view to_word) {
  RollbackRequest request;
  request.to_word = std::string(to_word);
  return rollback(game_id, request).error;
}

std::optional<MigrationStep> ReleaseRegistry::migration_step(
    std::string_view game_id, std::string_view from_word,
    std::string_view to_word) const {
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) return std::nullopt;
  const auto step = found->second.migrations.find(
      {std::string(from_word), std::string(to_word)});
  if (step == found->second.migrations.end()) return std::nullopt;
  return step->second;
}

MigrationPath ReleaseRegistry::migration_path(std::string_view game_id,
                                              std::string_view from_word,
                                              std::string_view to_word) const {
  MigrationPath path;
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) {
    path.error = MigrationError::unknown_game;
    return path;
  }
  const Game& game = found->second;
  const auto from = game.by_word.find(std::string(from_word));
  const auto to = game.by_word.find(std::string(to_word));
  if (from == game.by_word.end() || to == game.by_word.end()) {
    path.error = MigrationError::unknown_word;
    return path;
  }
  if (from->second == to->second) return path;
  if (from->second > to->second) {
    path.error = MigrationError::no_migration_path;
    return path;
  }
  for (std::size_t index = from->second + 1; index <= to->second; ++index) {
    const ReleaseRecord& release = game.releases[index];
    if (!release.declares_migration) continue; // the explicit noStateChange
    const auto step = game.migrations.find({release.previous_word, release.word});
    if (step == game.migrations.end()) {
      path.error = MigrationError::missing_migration;
      path.steps.clear();
      return path;
    }
    if (!step->second.validated) {
      path.error = MigrationError::unvalidated_migration;
      path.steps.clear();
      return path;
    }
    path.steps.push_back(step->second);
  }
  return path;
}

MigrationPath ReleaseRegistry::reverse_migration_path(
    std::string_view game_id, std::string_view from_word,
    std::string_view to_word) const {
  MigrationPath path;
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) {
    path.error = MigrationError::unknown_game;
    return path;
  }
  const Game& game = found->second;
  const auto from = game.by_word.find(std::string(from_word));
  const auto to = game.by_word.find(std::string(to_word));
  if (from == game.by_word.end() || to == game.by_word.end()) {
    path.error = MigrationError::unknown_word;
    return path;
  }
  if (from->second == to->second) return path;
  if (from->second < to->second) {
    path.error = MigrationError::no_reverse_path;
    return path;
  }
  for (std::size_t index = from->second; index > to->second; --index) {
    const ReleaseRecord& release = game.releases[index];
    if (!release.declares_migration) continue; // the explicit noStateChange
    const auto step = game.migrations.find({release.previous_word, release.word});
    if (step == game.migrations.end() ||
        step->second.reverse_transform_cid.empty()) {
      path.error = MigrationError::missing_reverse_migration;
      path.steps.clear();
      return path;
    }
    if (!step->second.reverse_validated) {
      path.error = MigrationError::unvalidated_reverse_migration;
      path.steps.clear();
      return path;
    }
    path.steps.push_back(step->second); // newest hop first
  }
  return path;
}

TakeDownResult ReleaseRegistry::take_down(std::string_view game_id,
                                          const TakeDownRequest& request) {
  TakeDownResult result;
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) {
    result.error = TakedownError::unknown_game;
    return result;
  }
  Game& game = found->second;
  if (game.record.taken_down) {
    result.error = TakedownError::already_taken_down;
    return result;
  }
  switch (request.reason) {
    case TakedownReason::dmca:
    case TakedownReason::legal_order:
    case TakedownReason::tos_violation:
    case TakedownReason::malware:
    case TakedownReason::owner_request:
      break;
    default:
      result.error = TakedownError::invalid_reason;
      return result;
  }
  if (request.detail.empty()) {
    result.error = TakedownError::empty_detail;
    return result;
  }
  if (request.actor_id.empty()) {
    result.error = TakedownError::empty_actor;
    return result;
  }

  // One transaction: everything above only validated, so a rejection left the
  // game, its releases, the audit trail and the ledger untouched.
  TakedownRecord record;
  record.game_id = game.record.game_id;
  record.reason = request.reason;
  record.detail = request.detail;
  record.actor_id = request.actor_id;
  record.taken_down_at = request.taken_down_at;
  record.live_word = game.record.live_word;

  game.record.taken_down = true;
  game.takedown = record;

  AuditEvent event;
  event.sequence = next_audit_sequence_++;
  event.game_id = record.game_id;
  event.action = "takedown";
  event.from_word = record.live_word;
  event.actor_id = record.actor_id;
  event.reason = std::string(name(record.reason)) + ": " + record.detail;
  event.at = record.taken_down_at;
  game.audit.push_back(event);

  result.record = std::move(record);
  return result;
}

std::optional<TakedownRecord> ReleaseRegistry::takedown(
    std::string_view game_id) const {
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) return std::nullopt;
  if (!found->second.record.taken_down) return std::nullopt;
  return found->second.takedown;
}

std::vector<AuditEvent> ReleaseRegistry::audit_log(std::string_view game_id) const {
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) return {};
  return found->second.audit;
}

std::optional<GameRecord> ReleaseRegistry::game(std::string_view game_id) const {
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) return std::nullopt;
  return found->second.record;
}

std::vector<ReleaseRecord> ReleaseRegistry::history(std::string_view game_id) const {
  const auto found = games_.find(std::string(game_id));
  if (found == games_.end()) return {};
  return found->second.releases;
}

}  // namespace poko::publishing
