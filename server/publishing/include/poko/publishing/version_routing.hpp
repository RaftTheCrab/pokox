// PUB-07: version routing for updates and migrations (docs/plan/08 "Updates
// and rollback"). A client asks which release to run given its own build
// position: when the live release's minimum client position is met it runs the
// live word; an older client gets the newest release it can run and is told to
// update; a client below every floor gets no route at all. A session that
// joined at a word keeps that exact word (the matchmaker filters slots by
// exact word), so `resolve_word` returns the release a session may be placed
// in. Routing never goes above the live pointer: a rolled-back release is not
// served to new clients.
//
// Saved state travels between words through declared migration steps: every
// release whose state schema changed records one step from its previous word,
// and a release that changed nothing is the explicit noStateChange. The path
// walk lives on the registry (`migration_path`); this module only resolves
// routes.
#pragma once

#include "poko/publishing/release_registry.hpp"

#include <cstdint>
#include <string_view>

namespace poko::publishing {

enum class RoutingError : std::uint8_t {
  none,                  // a release was chosen
  unknown_game,          // no such game_id
  no_release,            // the game has no published release
  no_compatible_release, // every release needs a newer client than this one
  unknown_word,          // the session word is not a release of the game
  taken_down,            // the game was taken down; nothing resolves for it
};

[[nodiscard]] std::string_view name(RoutingError error);

// One plain-language sentence per error; empty for `none`.
[[nodiscard]] std::string_view studio_explanation(RoutingError error);

enum class RouteKind : std::uint8_t {
  live,     // the live word itself
  fallback, // an older word this client can run until it updates
};

struct ClientRoute {
  RoutingError error{RoutingError::none};
  RouteKind kind{RouteKind::live};
  ReleaseRecord release;
  bool update_required{false};

  [[nodiscard]] bool ok() const { return error == RoutingError::none; }
};

// Routes a client at `client_position` to the release it should run.
[[nodiscard]] ClientRoute route_for_client(const ReleaseRegistry& registry,
                                           std::string_view game_id,
                                           std::uint64_t client_position);

// The release a session placed at `word` runs; live or rolled-back history,
// but always an existing release of the game.
[[nodiscard]] Resolved resolve_word(const ReleaseRegistry& registry,
                                    std::string_view game_id,
                                    std::string_view word);

}  // namespace poko::publishing
