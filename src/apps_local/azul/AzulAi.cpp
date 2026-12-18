#include "AzulAi.h"

namespace azul {

namespace {

constexpr int kRowProgress[6] = {0, 1, 4, 9, 16, 20};
constexpr int kColProgress[6] = {0, 2, 7, 16, 32, 70};
constexpr int kMotifProgress[6] = {0, 2, 8, 19, 38, 100};
constexpr int kColAffinity[kWallSize] = {0, 3, 6, 3, 0};

// Evaluates a single player's board, projecting completed pattern lines onto
// their wall and penalizing floor overflow and stalled partial lines.
int evaluatePlayer(const Game& game, const int playerIdx, const bool roundScored) {
  const PlayerBoard& board = game.players[playerIdx];
  int total = static_cast<int>(board.score) * 10;

  uint8_t projWall[kWallSize];
  for (int r = 0; r < kWallSize; ++r) projWall[r] = board.wallMask[r];

  int projScore = static_cast<int>(board.score);
  int partialValue = 0;
  int remainingInOffer[kMotifCount] = {0, 0, 0, 0, 0};

  if (!roundScored) {
    for (int m = 0; m < kMotifCount; ++m) remainingInOffer[m] = game.center[m];
    for (int f = 0; f < kFactoryCount; ++f) {
      for (int s = 0; s < kFactorySize; ++s) {
        const uint8_t t = game.factories[f][s];
        if (t < kMotifCount) remainingInOffer[t]++;
      }
    }

    for (int r = 0; r < kPatternLines; ++r) {
      const int cnt = board.lineCount[r];
      if (cnt == 0) continue;
      const uint8_t motif = board.lineMotif[r];
      if (motif >= kMotifCount) continue;
      const int cap = r + 1;
      const int col = wallCol(r, motif);

      if (cnt == cap) {
        projWall[r] = static_cast<uint8_t>(projWall[r] | static_cast<uint8_t>(1u << col));
        const int adjPts = wallPlacementScore(projWall, r, col);
        projScore += adjPts;
        total += adjPts * 10;
        partialValue += kColAffinity[col];
      } else {
        const int needed = cap - cnt;
        // Partial progress is worth more if the motif is still available in
        // this round's offer; otherwise an unfinished big row carries risk.
        if (remainingInOffer[motif] >= needed) {
          partialValue += cnt * 6 + kColAffinity[col] / 2;
        } else {
          partialValue += cnt * 3 - needed * 4;
        }
      }
    }

    const int floorPen = floorPenaltyForCount(board.floorCount);
    const int effectivePen = projScore < floorPen ? projScore : floorPen;
    total -= effectivePen * 10;
    // Extra discouragement against piling tiles onto the floor even at 0 score.
    if (floorPen > effectivePen) {
      total -= (floorPen - effectivePen) * 3;
    }
  }

  // Row, column, and motif-set progression on projected wall.
  int rowCounts[kWallSize] = {0, 0, 0, 0, 0};
  int colCounts[kWallSize] = {0, 0, 0, 0, 0};
  int motifCounts[kMotifCount] = {0, 0, 0, 0, 0};
  bool completesGame = false;

  for (int r = 0; r < kWallSize; ++r) {
    for (int c = 0; c < kWallSize; ++c) {
      if ((projWall[r] & (1u << c)) == 0) continue;
      rowCounts[r]++;
      colCounts[c]++;
      motifCounts[wallMotif(r, c)]++;
    }
    if (rowCounts[r] == kWallSize) completesGame = true;
  }

  int bonusValue = 0;
  for (int i = 0; i < kWallSize; ++i) {
    bonusValue += kRowProgress[rowCounts[i]];
    bonusValue += kColProgress[colCounts[i]];
    bonusValue += kMotifProgress[motifCounts[i]];
  }

  // Tempo bonus for holding First-Player token for next round.
  int tempo = 0;
  if (!roundScored && game.centerHasFirstPlayer == 0 && game.nextFirstPlayer == static_cast<uint8_t>(playerIdx)) {
    tempo = 15;
  }

  // Slight preference for triggering game end when ahead, or avoiding it if behind.
  int endBonus = 0;
  if (completesGame && !roundScored) {
    const int oppScore = static_cast<int>(game.players[playerIdx ^ 1].score);
    endBonus = (projScore >= oppScore) ? 18 : -18;
  }

  return total + partialValue + bonusValue + tempo + endBonus;
}

// Bonus for drafting a motif that the opponent is actively building on a
// partial pattern line (hate-drafting).
int hateDraftBonus(const Game& before, const Move move, const int mover) {
  const PlayerBoard& opp = before.players[mover ^ 1];
  const int taken = sourceCount(before, move.src, move.motif);
  int denial = 0;
  for (int r = 0; r < kPatternLines; ++r) {
    if (opp.lineCount[r] > 0 && opp.lineCount[r] < r + 1 && opp.lineMotif[r] == move.motif) {
      const int oppNeeds = (r + 1) - opp.lineCount[r];
      if (taken >= oppNeeds) {
        denial += 10 + r * 3;
      } else {
        denial += taken * 3;
      }
    }
  }
  return denial;
}

// Evaluates `move` at 1-ply depth.
int scoreMove1Ply(const Game& game, const Move move, const Difficulty difficulty) {
  Game next = game;
  if (!applyMove(next, move)) return -1000000;

  const int mover = static_cast<int>(game.turn);
  if (difficulty == Difficulty::Easy) {
    // Easy focuses on its own board without actively hate-drafting.
    const bool scored = next.currentPhase() != Phase::Drafting;
    return evaluatePlayer(next, mover, scored);
  }

  int val = evaluateBoard(next, mover);
  val += hateDraftBonus(game, move, mover);
  return val;
}

struct ScoredMove {
  Move move;
  int score;
};

constexpr int kHardBeam = 10;

// Inserts a candidate into a fixed-size descending top-K list.
void insertTopK(ScoredMove* top, int& count, const int cap, const Move move, const int score) {
  if (count < cap) {
    top[count++] = ScoredMove{move, score};
  } else if (score <= top[count - 1].score) {
    return;
  } else {
    top[count - 1] = ScoredMove{move, score};
  }
  for (int i = count - 1; i > 0 && top[i].score > top[i - 1].score; --i) {
    const ScoredMove tmp = top[i];
    top[i] = top[i - 1];
    top[i - 1] = tmp;
  }
}

// Finds the best evaluation `perspective` can achieve after opponent plays
// their strongest 1-ply response.
int worstCaseAfterReply(const Game& afterOurMove, const int perspective) {
  if (afterOurMove.currentPhase() != Phase::Drafting) {
    return evaluateBoard(afterOurMove, perspective);
  }
  const int opp = static_cast<int>(afterOurMove.turn);
  const PlayerBoard& oppBoard = afterOurMove.players[opp];

  int bestOppEval = -1000000;
  bool foundAny = false;

  for (uint8_t src = 0; src <= kSourceCenter; ++src) {
    for (uint8_t motif = 0; motif < kMotifCount; ++motif) {
      if (sourceCount(afterOurMove, src, motif) <= 0) continue;
      for (uint8_t dest = 0; dest <= kDestFloor; ++dest) {
        if (dest < kPatternLines && !canPlaceOnLine(oppBoard, motif, dest)) continue;
        Game reply = afterOurMove;
        applyMove(reply, Move{src, motif, dest});
        const int oppEval = evaluateBoard(reply, opp);
        if (!foundAny || oppEval > bestOppEval) {
          bestOppEval = oppEval;
          foundAny = true;
        }
      }
    }
  }
  return foundAny ? -bestOppEval : evaluateBoard(afterOurMove, perspective);
}

}  // namespace

int evaluateBoard(const Game& game, const int perspective) {
  const int me = perspective & 1;
  const int opp = me ^ 1;

  if (game.currentPhase() == Phase::GameOver) {
    const int diff = static_cast<int>(game.players[me].score) - static_cast<int>(game.players[opp].score);
    int winBonus = 0;
    if (game.winner == static_cast<uint8_t>(me)) {
      winBonus = 5000;
    } else if (game.winner == static_cast<uint8_t>(opp)) {
      winBonus = -5000;
    }
    return diff * 100 + winBonus;
  }

  const bool scored = game.currentPhase() == Phase::RoundOver;
  return evaluatePlayer(game, me, scored) - evaluatePlayer(game, opp, scored);
}

bool chooseAiMove(const Game& game, const Difficulty difficulty, uint32_t& rng, Move& outMove) {
  if (game.currentPhase() != Phase::Drafting) return false;

  const int mover = static_cast<int>(game.turn);
  const PlayerBoard& board = game.players[mover];

  if (difficulty == Difficulty::Hard) {
    ScoredMove top[kHardBeam];
    int topCount = 0;

    for (uint8_t src = 0; src <= kSourceCenter; ++src) {
      for (uint8_t motif = 0; motif < kMotifCount; ++motif) {
        if (sourceCount(game, src, motif) <= 0) continue;
        for (uint8_t dest = 0; dest <= kDestFloor; ++dest) {
          if (dest < kPatternLines && !canPlaceOnLine(board, motif, dest)) continue;
          const Move mv{src, motif, dest};
          const int h = scoreMove1Ply(game, mv, Difficulty::Medium);
          insertTopK(top, topCount, kHardBeam, mv, h);
        }
      }
    }
    if (topCount == 0) return false;

    int bestScore = -2000000;
    Move bestMove = top[0].move;
    int ties = 0;
    for (int i = 0; i < topCount; ++i) {
      Game next = game;
      applyMove(next, top[i].move);
      const int minimaxVal = worstCaseAfterReply(next, mover);
      // Small tie-break bonus from 1-ply heuristic so equivalent replies prefer
      // stronger immediate positioning.
      const int combined = minimaxVal * 4 + top[i].score;
      if (combined > bestScore) {
        bestScore = combined;
        bestMove = top[i].move;
        ties = 1;
      } else if (combined == bestScore) {
        ties++;
        if ((nextRng(rng) % static_cast<uint32_t>(ties)) == 0) {
          bestMove = top[i].move;
        }
      }
    }
    outMove = bestMove;
    return true;
  }

  // Easy and Medium: single pass over all legal moves, zero big stack buffers.
  ScoredMove top[4];
  int topCount = 0;
  const int keep = difficulty == Difficulty::Easy ? 4 : 1;

  Move bestMove{};
  int bestScore = -2000000;
  int ties = 0;
  bool found = false;

  for (uint8_t src = 0; src <= kSourceCenter; ++src) {
    for (uint8_t motif = 0; motif < kMotifCount; ++motif) {
      if (sourceCount(game, src, motif) <= 0) continue;
      for (uint8_t dest = 0; dest <= kDestFloor; ++dest) {
        if (dest < kPatternLines && !canPlaceOnLine(board, motif, dest)) continue;
        const Move mv{src, motif, dest};
        const int score = scoreMove1Ply(game, mv, difficulty);
        found = true;

        if (difficulty == Difficulty::Easy) {
          // Add bounded randomness so Easy plays reasonably but makes human-like slips.
          const int jitter = static_cast<int>(nextRng(rng) % 45u) - 22;
          insertTopK(top, topCount, keep, mv, score + jitter);
        } else {
          if (score > bestScore) {
            bestScore = score;
            bestMove = mv;
            ties = 1;
          } else if (score == bestScore) {
            ties++;
            if ((nextRng(rng) % static_cast<uint32_t>(ties)) == 0) {
              bestMove = mv;
            }
          }
        }
      }
    }
  }

  if (!found) return false;
  if (difficulty == Difficulty::Easy) {
    // Pick among the top candidates, favouring the best two.
    const int idx =
        topCount > 1 && (nextRng(rng) % 3u) == 0 ? static_cast<int>(nextRng(rng) % static_cast<uint32_t>(topCount)) : 0;
    outMove = top[idx].move;
  } else {
    outMove = bestMove;
  }
  return true;
}

}  // namespace azul
