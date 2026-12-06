// GAME-06: leaderboards (plan 02). Scores are server-owned: only a submission
// the server has validated can enter the board, and a player's recorded score
// never goes down, so a replay cannot overwrite a better run.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::economy {

inline constexpr std::int64_t kMaxScore = 1'000'000'000;

struct ScoreRow {
  std::string player;
  std::int64_t score = 0;
};

enum class ScoreError {
  kNone,
  kUnvalidated,
  kNegative,
  kTooLarge,
};

struct SubmitResult {
  ScoreError error = ScoreError::kNone;
  std::int64_t rank = 0;
};

// Inserts or improves a player's score. Ranks are 1-based and best-first; a
// lower score than the player's recorded best is ignored (rank still reported).
[[nodiscard]] SubmitResult submit_score(std::vector<ScoreRow>& board,
                                        std::string_view player,
                                        std::int64_t score,
                                        bool server_validated);

// Best-first view capped at `count` entries; the board itself is unchanged.
[[nodiscard]] std::vector<ScoreRow> top_scores(const std::vector<ScoreRow>& board,
                                               std::size_t count);

// 1-based rank of the player on the given board, 0 when absent.
[[nodiscard]] std::int64_t rank_of(const std::vector<ScoreRow>& board,
                                   std::string_view player);

}  // namespace poko::economy
