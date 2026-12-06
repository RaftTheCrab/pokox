#include "poko/economy/leaderboard.hpp"

#include <algorithm>

namespace poko::economy {

SubmitResult submit_score(std::vector<ScoreRow>& board,
                          std::string_view player,
                          std::int64_t score,
                          bool server_validated) {
  SubmitResult result;
  if (!server_validated) {
    result.error = ScoreError::kUnvalidated;
    return result;
  }
  if (score < 0) {
    result.error = ScoreError::kNegative;
    return result;
  }
  if (score > kMaxScore) {
    result.error = ScoreError::kTooLarge;
    return result;
  }
  for (ScoreRow& row : board) {
    if (row.player == player) {
      if (score > row.score) row.score = score;
      result.rank = rank_of(board, player);
      return result;
    }
  }
  board.push_back(ScoreRow{std::string(player), score});
  result.rank = rank_of(board, player);
  return result;
}

std::vector<ScoreRow> top_scores(const std::vector<ScoreRow>& board,
                                 std::size_t count) {
  std::vector<ScoreRow> rows = board;
  // Best-first; equal scores break on player id so the view is identical
  // across servers regardless of submission arrival order.
  std::sort(rows.begin(), rows.end(),
            [](const ScoreRow& a, const ScoreRow& b) {
              if (a.score != b.score) return a.score > b.score;
              return a.player < b.player;
            });
  if (rows.size() > count) rows.resize(count);
  return rows;
}

std::int64_t rank_of(const std::vector<ScoreRow>& board,
                     std::string_view player) {
  for (const ScoreRow& row : board) {
    if (row.player != player) continue;
    std::int64_t ahead = 0;
    for (const ScoreRow& other : board) {
      if (other.score > row.score) ++ahead;
    }
    return ahead + 1;
  }
  return 0;
}

}  // namespace poko::economy
