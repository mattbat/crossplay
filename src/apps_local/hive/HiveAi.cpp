#include "HiveAi.h"

namespace hiveai {

namespace {

constexpr int kInf = 32000;
constexpr int kMateScore = 30000;

// Non-linear penalty for occupied neighbors around a Queen (0..6).
constexpr int kQueenSurround[7] = {0, 35, 95, 220, 480, 1150, kMateScore};

constexpr int kMobileValue[5] = {
    25,  // Queen
    42,  // Beetle
    30,  // Grasshopper
    22,  // Spider
    56,  // Ant
};

constexpr int kPinnedPenalty[5] = {
    -15,  // Queen
    -10,  // Beetle
    -8,   // Grasshopper
    -6,   // Spider
    -20,  // Ant
};

uint32_t mixSeed(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}

int moveJitter(const hive::Move& m, const uint32_t seed, const int jitter) {
  if (jitter <= 0) return 0;
  uint32_t h = seed;
  h ^= static_cast<uint32_t>(m.piece) * 2654435761u;
  h ^= static_cast<uint32_t>(static_cast<uint8_t>(m.toQ)) * 2246822519u;
  h ^= static_cast<uint32_t>(static_cast<uint8_t>(m.toR)) * 3266489917u;
  h ^= static_cast<uint32_t>(m.isPlace) * 668265263u;
  h = mixSeed(h);
  const int span = jitter * 2 + 1;
  return static_cast<int>(h % static_cast<uint32_t>(span)) - jitter;
}

int16_t scoreMoveForOrdering(const hive::Game& g, const hive::Move& m, const hive::Move& pvMove,
                             const bool hasPv) {
  if (hasPv && m == pvMove) return 20000;
  if (m.isPlace == hive::kMovePass) return -1000;

  int score = 0;
  const uint8_t me = g.toMove;
  const uint8_t opp = hive::other(me);
  const hive::Bug bug = hive::pieceBug(m.piece);

  const hive::PiecePos& oppQ = g.pieces[hive::queenId(opp)];
  const hive::PiecePos& myQ = g.pieces[hive::queenId(me)];

  if (oppQ.level >= 0) {
    const int dist = hive::hexDist(m.toQ, m.toR, oppQ.q, oppQ.r);
    if (dist == 0 && bug == hive::Bug::Beetle) {
      // Climbing directly onto the opponent's Queen.
      score += 1800;
    } else if (dist == 1) {
      // Placing or moving directly adjacent to opponent's Queen.
      const int oppNbrs = hive::queenNeighbors(g, opp);
      if (oppNbrs == 5) {
        score += 5000;
      } else if (oppNbrs == 4) {
        score += 1200;
      } else {
        score += 550;
      }
      // Bonus if not already adjacent to opponent Queen (avoid pointless shuffle around it).
      if (m.isPlace == hive::kMoveSlide) {
        const int fromDist = hive::hexDist(g.pieces[m.piece].q, g.pieces[m.piece].r, oppQ.q, oppQ.r);
        if (fromDist == 1) score -= 500;
      }
    } else if (dist == 2 && (bug == hive::Bug::Beetle || bug == hive::Bug::Ant)) {
      score += 180;
    }
  }

  if (m.isPlace == hive::kMovePlace) {
    if (bug == hive::Bug::Queen) {
      const uint8_t turns = hive::turnsTaken(g, me);
      score += (turns >= 1 && turns <= 2) ? 350 : 120;
    } else if (bug == hive::Bug::Ant) {
      score += 200;
    } else if (bug == hive::Bug::Beetle) {
      score += 160;
    } else if (bug == hive::Bug::Grasshopper) {
      score += 140;
    } else {
      score += 90;
    }
  } else {
    // Board slide / climb.
    if (bug == hive::Bug::Queen && myQ.level >= 0) {
      const int myNbrs = hive::queenNeighbors(g, me);
      if (myNbrs >= 3) score += 450;
    } else if (bug == hive::Bug::Ant) {
      score += 160;
    } else if (bug == hive::Bug::Beetle) {
      score += 140;
    } else if (bug == hive::Bug::Grasshopper) {
      score += 120;
    } else {
      score += 70;
    }
  }

  if (score > 19000) score = 19000;
  if (score < -19000) score = -19000;
  return static_cast<int16_t>(score);
}

struct SearchContext {
  Workspace* ws = nullptr;
  uint32_t nodes = 0;
  uint32_t budget = 1600;
  uint32_t seed = 1;
  int jitter = 0;
  bool aborted = false;
  hive::Move rootPv = hive::Move::pass();
  bool hasRootPv = false;
};

int negamax(const hive::Game& g, const int depth, int alpha, int beta, const int ply, SearchContext& ctx) {
  ++ctx.nodes;
  if (ctx.nodes >= ctx.budget) {
    ctx.aborted = true;
    return evaluate(g, g.toMove);
  }

  if (hive::over(g)) {
    if (g.winner == hive::kDraw) return 0;
    return g.winner == g.toMove ? (kMateScore - ply) : (-kMateScore + ply);
  }

  if (depth <= 0 || ply >= kMaxSearchDepth) {
    return evaluate(g, g.toMove);
  }

  hive::Move* moves = ctx.ws->plyMoves[ply];
  int16_t* order = ctx.ws->plyOrder[ply];
  const int count = hive::generateMoves(g, moves);
  if (count == 0) return 0;

  for (int i = 0; i < count; ++i) {
    order[i] = scoreMoveForOrdering(g, moves[i], ctx.rootPv, ply == 0 && ctx.hasRootPv);
  }

  int best = -kInf;
  for (int i = 0; i < count; ++i) {
    // Incremental selection sort: pick highest-ordered remaining move.
    int bestIdx = i;
    int16_t bestOrd = order[i];
    for (int j = i + 1; j < count; ++j) {
      if (order[j] > bestOrd) {
        bestOrd = order[j];
        bestIdx = j;
      }
    }
    if (bestIdx != i) {
      const hive::Move tm = moves[i];
      moves[i] = moves[bestIdx];
      moves[bestIdx] = tm;
      const int16_t to = order[i];
      order[i] = order[bestIdx];
      order[bestIdx] = to;
    }

    hive::Game child = g;
    hive::applyUnchecked(child, moves[i]);
    const int score = -negamax(child, depth - 1, -beta, -alpha, ply + 1, ctx);
    if (ctx.aborted) return best > -kInf ? best : alpha;

    if (score > best) best = score;
    if (score > alpha) alpha = score;
    if (alpha >= beta) break;
  }
  return best;
}

}  // namespace

Settings settingsFor(const hive::Level level) {
  switch (level) {
    case hive::Level::Easy:
      return Settings{1, 260, 45};
    case hive::Level::Medium:
      return Settings{2, 1600, 8};
    case hive::Level::Hard:
      return Settings{3, 7500, 0};
    case hive::Level::Count_:
      break;
  }
  return Settings{2, 1600, 8};
}

int evaluate(const hive::Game& g, const uint8_t perspective) {
  if (hive::over(g)) {
    if (g.winner == hive::kDraw) return 0;
    return g.winner == perspective ? kMateScore : -kMateScore;
  }

  const uint8_t opp = hive::other(perspective);
  int score = 0;

  // 1. Queen surround count (primary win condition).
  const hive::PiecePos& myQ = g.pieces[hive::queenId(perspective)];
  const hive::PiecePos& oppQ = g.pieces[hive::queenId(opp)];
  const int myQNbrs = hive::queenNeighbors(g, perspective);
  const int oppQNbrs = hive::queenNeighbors(g, opp);
  score += kQueenSurround[oppQNbrs] - kQueenSurround[myQNbrs];

  // 2. Articulation points + stack tops for mobility and Beetle control.
  hive::HexCoord hexes[hive::kPieceCount];
  int hexCount = 0;
  uint32_t artMask = 0;
  hive::articulationHexes(g, hexes, hexCount, artMask);

  // Track highest level at each occupied hex.
  int8_t maxLevel[hive::kPieceCount];
  for (int i = 0; i < hexCount; ++i) maxLevel[i] = -1;
  for (uint8_t id = 0; id < hive::kPieceCount; ++id) {
    const hive::PiecePos& p = g.pieces[id];
    if (p.level < 0) continue;
    for (int i = 0; i < hexCount; ++i) {
      if (hexes[i].q == p.q && hexes[i].r == p.r) {
        if (p.level > maxLevel[i]) maxLevel[i] = p.level;
        break;
      }
    }
  }

  int myMobile = 0;
  int oppMobile = 0;
  int myReserve = 0;
  int oppReserve = 0;

  for (uint8_t id = 0; id < hive::kPieceCount; ++id) {
    const hive::PiecePos& p = g.pieces[id];
    const uint8_t c = hive::pieceColor(id);
    const int sign = (c == perspective) ? 1 : -1;
    const hive::Bug bug = hive::pieceBug(id);
    const int bIdx = static_cast<int>(bug);

    if (p.level < 0) {
      if (c == perspective) {
        ++myReserve;
      } else {
        ++oppReserve;
      }
      continue;
    }

    int hIdx = -1;
    for (int i = 0; i < hexCount; ++i) {
      if (hexes[i].q == p.q && hexes[i].r == p.r) {
        hIdx = i;
        break;
      }
    }

    const bool onTop = (hIdx >= 0 && p.level == maxLevel[hIdx]);
    const bool pinnedByHive = (p.level == 0 && hIdx >= 0 && (artMask & (1u << hIdx)) != 0);
    const bool canMove = onTop && !pinnedByHive && hive::queenPlaced(g, c);

    if (canMove) {
      score += sign * kMobileValue[bIdx];
      if (c == perspective) {
        ++myMobile;
      } else {
        ++oppMobile;
      }
    } else if (!onTop) {
      // Covered by a Beetle: severely restricted.
      score += sign * (kPinnedPenalty[bIdx] * 2);
    } else {
      score += sign * kPinnedPenalty[bIdx];
    }

    // Beetle positional bonuses (climbing onto or threatening enemy Queen).
    const hive::PiecePos& targetQ = (c == perspective) ? oppQ : myQ;
    if (targetQ.level >= 0) {
      const int dist = hive::hexDist(p.q, p.r, targetQ.q, targetQ.r);
      if (bug == hive::Bug::Beetle && onTop) {
        if (dist == 0 && p.level > 0) {
          score += sign * 290;  // sitting directly on top of enemy Queen
        } else if (dist == 1) {
          score += sign * (p.level > 0 ? 120 : 60);
        } else if (dist == 2 && canMove) {
          score += sign * 28;
        }
      } else if (canMove && bug != hive::Bug::Queen) {
        if (dist == 1) {
          score += sign * 24;
        } else if (dist == 2) {
          score += sign * 14;
        }
      }
    }
  }

  // Threat synergy: surrounding enemy Queen with mobile attackers ready.
  if (oppQNbrs >= 4 && myMobile > 0) score += 90;
  if (myQNbrs >= 4 && oppMobile > 0) score -= 90;

  // Healthy deployment balance (deploy pieces while keeping a few reserve drops).
  const int myDeployed = hive::kPiecesPerPlayer - myReserve;
  const int oppDeployed = hive::kPiecesPerPlayer - oppReserve;
  score += (myDeployed - oppDeployed) * 14;

  // Tempo bonus for side to move.
  score += (g.toMove == perspective) ? 18 : -18;
  return score;
}

hive::Move chooseMove(const hive::Game& g, const Settings& settings, const uint32_t seed, Workspace* ws,
                      Stats* outStats) {
  Stats localStats{};
  if (hive::over(g)) {
    if (outStats != nullptr) *outStats = localStats;
    return hive::Move::pass();
  }

  // Fallback when no Workspace could be allocated: stack-safe 1-ply greedy scan.
  if (ws == nullptr) {
    hive::Move moves[hive::kMaxMoves];
    const int count = hive::generateMoves(g, moves);
    if (count <= 0) {
      if (outStats != nullptr) *outStats = localStats;
      return hive::Move::pass();
    }
    hive::Move bestMove = moves[0];
    int bestScore = -kInf - 1;
    const uint8_t me = g.toMove;
    for (int i = 0; i < count; ++i) {
      hive::Game child = g;
      hive::applyUnchecked(child, moves[i]);
      const int s = evaluate(child, me) + moveJitter(moves[i], seed, settings.jitter);
      ++localStats.nodes;
      if (s > bestScore) {
        bestScore = s;
        bestMove = moves[i];
      }
    }
    localStats.completedDepth = 1;
    localStats.bestScore = bestScore;
    if (outStats != nullptr) *outStats = localStats;
    return bestMove;
  }

  hive::Move* rootMoves = ws->plyMoves[0];
  int16_t* rootOrder = ws->plyOrder[0];
  const int rootCount = hive::generateMoves(g, rootMoves);
  if (rootCount <= 0) {
    if (outStats != nullptr) *outStats = localStats;
    return hive::Move::pass();
  }
  if (rootCount == 1) {
    localStats.nodes = 1;
    localStats.completedDepth = 1;
    if (outStats != nullptr) *outStats = localStats;
    return rootMoves[0];
  }

  SearchContext ctx;
  ctx.ws = ws;
  ctx.budget = settings.nodeBudget > 0 ? settings.nodeBudget : 100;
  ctx.seed = seed;
  ctx.jitter = settings.jitter;

  hive::Move bestOverall = rootMoves[0];
  int bestOverallScore = -kInf;
  int maxDepth = settings.maxDepth;
  if (maxDepth < 1) maxDepth = 1;
  if (maxDepth > kMaxSearchDepth) maxDepth = kMaxSearchDepth;

  const uint8_t me = g.toMove;

  for (int depth = 1; depth <= maxDepth; ++depth) {
    for (int i = 0; i < rootCount; ++i) {
      rootOrder[i] = scoreMoveForOrdering(g, rootMoves[i], bestOverall, depth > 1);
    }

    int alpha = -kInf;
    const int beta = kInf;
    hive::Move iterBest = rootMoves[0];
    int iterBestScore = -kInf - 1;
    bool completed = true;

    for (int i = 0; i < rootCount; ++i) {
      int bestIdx = i;
      int16_t bestOrd = rootOrder[i];
      for (int j = i + 1; j < rootCount; ++j) {
        if (rootOrder[j] > bestOrd) {
          bestOrd = rootOrder[j];
          bestIdx = j;
        }
      }
      if (bestIdx != i) {
        const hive::Move tm = rootMoves[i];
        rootMoves[i] = rootMoves[bestIdx];
        rootMoves[bestIdx] = tm;
        const int16_t to = rootOrder[i];
        rootOrder[i] = rootOrder[bestIdx];
        rootOrder[bestIdx] = to;
      }

      hive::Game child = g;
      hive::applyUnchecked(child, rootMoves[i]);

      int score = 0;
      if (hive::over(child)) {
        ++ctx.nodes;
        if (child.winner == hive::kDraw) {
          score = 0;
        } else {
          score = (child.winner == me) ? (kMateScore - 1) : (-kMateScore + 1);
        }
      } else if (depth == 1) {
        ++ctx.nodes;
        score = evaluate(child, me);
      } else {
        score = -negamax(child, depth - 1, -beta, -alpha, 1, ctx);
      }

      if (ctx.aborted) {
        // Still allow depth-1 partial scan to pick the best move evaluated so far.
        if (depth == 1 && score > iterBestScore) {
          iterBestScore = score;
          iterBest = rootMoves[i];
        }
        completed = false;
        break;
      }

      // Apply deterministic jitter only to non-mate scores so Easy mode still takes wins.
      int adjScore = score;
      if (score < kMateScore - 500 && score > -kMateScore + 500) {
        adjScore += moveJitter(rootMoves[i], seed, settings.jitter);
      }

      if (adjScore > iterBestScore) {
        iterBestScore = adjScore;
        iterBest = rootMoves[i];
      }
      if (score > alpha) alpha = score;

      // Short-circuit if we found an immediate forced mate.
      if (score >= kMateScore - 10) break;
    }

    if (completed || depth == 1) {
      bestOverall = iterBest;
      bestOverallScore = iterBestScore;
      ctx.rootPv = iterBest;
      ctx.hasRootPv = true;
      localStats.completedDepth = depth;
      localStats.bestScore = bestOverallScore;
    }
    if (ctx.aborted || bestOverallScore >= kMateScore - 10) break;
  }

  localStats.nodes = ctx.nodes;
  localStats.budgetExhausted = ctx.aborted;
  if (outStats != nullptr) *outStats = localStats;
  return bestOverall;
}

}  // namespace hiveai
