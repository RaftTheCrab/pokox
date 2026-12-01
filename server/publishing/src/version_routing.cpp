#include "poko/publishing/version_routing.hpp"

#include <string>

namespace poko::publishing {

std::string_view name(RoutingError error) {
  static constexpr std::string_view kNames[] = {
      "none",   "unknown_game", "no_release", "no_compatible_release",
      "unknown_word", "taken_down",
  };
  const auto index = static_cast<std::size_t>(error);
  if (index >= std::size(kNames)) return "unknown";
  return kNames[index];
}

std::string_view studio_explanation(RoutingError error) {
  switch (error) {
    case RoutingError::none:
      return {};
    case RoutingError::unknown_game:
      return "No game is registered under that id.";
    case RoutingError::no_release:
      return "The game has no published release yet.";
    case RoutingError::no_compatible_release:
      return "Every release needs a newer client than this one.";
    case RoutingError::unknown_word:
      return "That word is not a release of this game.";
    case RoutingError::taken_down:
      return "This game was taken down and no longer routes.";
  }
  return "The route was refused for an unknown reason.";
}

ClientRoute route_for_client(const ReleaseRegistry& registry,
                             std::string_view game_id,
                             std::uint64_t client_position) {
  ClientRoute route;
  const Resolved live = registry.resolve_live(game_id);
  if (live.error == RegistryError::unknown_game) {
    route.error = RoutingError::unknown_game;
    return route;
  }
  if (live.error == RegistryError::taken_down) {
    route.error = RoutingError::taken_down;
    return route;
  }
  if (live.error == RegistryError::no_release) {
    route.error = RoutingError::no_release;
    return route;
  }
  if (live.release.min_client_pos <= client_position) {
    route.kind = RouteKind::live;
    route.release = live.release;
    return route;
  }

  // Walk back from the live word, never above the pointer: a rolled-back
  // release is not served to new clients. The newest release this client can
  // run lets it keep playing while it updates.
  const std::vector<ReleaseRecord> releases = registry.history(game_id);
  for (auto entry = releases.rbegin(); entry != releases.rend(); ++entry) {
    if (entry->position > live.release.position) continue;
    if (entry->min_client_pos <= client_position) {
      route.kind = RouteKind::fallback;
      route.release = *entry;
      route.update_required = true;
      return route;
    }
  }
  route.error = RoutingError::no_compatible_release;
  route.update_required = true;
  return route;
}

Resolved resolve_word(const ReleaseRegistry& registry, std::string_view game_id,
                      std::string_view word) {
  Resolved resolved;
  const std::optional<GameRecord> game = registry.game(game_id);
  if (!game.has_value()) {
    resolved.error = RegistryError::unknown_game;
    return resolved;
  }
  if (game->taken_down) {
    resolved.error = RegistryError::taken_down;
    return resolved;
  }
  for (const ReleaseRecord& release : registry.history(game_id)) {
    if (release.word == word) {
      resolved.release = release;
      return resolved;
    }
  }
  resolved.error = RegistryError::unknown_word;
  return resolved;
}

}  // namespace poko::publishing
