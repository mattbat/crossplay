#include "AzulCore.h"

namespace azul {

namespace {

uint8_t drawTileFromBag(Game& game) {
  int total = bagTileCount(game);
  if (total == 0) {
    for (int m = 0; m < kMotifCount; ++m) {
      game.bag[m] = static_cast<uint8_t>(game.bag[m] + game.lid[m]);
      game.lid[m] = 0;
    }
    total = bagTileCount(game);
    if (total == 0) return kNoMotif;
  }

  const uint32_t roll = nextRng(game.rng) % static_cast<uint32_t>(total);
  uint32_t acc = 0;
  for (int m = 0; m < kMotifCount; ++m) {
    acc += game.bag[m];
    if (roll < acc) {
      game.bag[m]--;
      return static_cast<uint8_t>(m);
    }
  }
  return kNoMotif;
}

void sortFactory(uint8_t tiles[kFactorySize]) {
  for (int i = 0; i < kFactorySize; ++i) {
    for (int j = i + 1; j < kFactorySize; ++j) {
      if (tiles[j] < tiles[i]) {
        const uint8_t tmp = tiles[i];
        tiles[i] = tiles[j];
        tiles[j] = tmp;
      }
    }
  }
}

void dealFactories(Game& game) {
  for (int m = 0; m < kMotifCount; ++m) game.center[m] = 0;
  game.centerHasFirstPlayer = 1;
  // Default nextFirstPlayer to whoever opens this round, covering the
  // theoretical edge case where every factory holds 4 identical tiles and no
  // tile ever enters the center.
  game.nextFirstPlayer = game.turn;

  for (int f = 0; f < kFactoryCount; ++f) {
    for (int s = 0; s < kFactorySize; ++s) {
      game.factories[f][s] = drawTileFromBag(game);
    }
    sortFactory(game.factories[f]);
  }
}

void addToFloor(Game& game, PlayerBoard& board, const uint8_t tile) {
  if (board.floorCount < kFloorCap) {
    board.floorTiles[board.floorCount++] = tile;
  } else if (tile < kMotifCount) {
    game.lid[tile]++;
  }
}

void finalizeEndGame(Game& game) {
  int completeRows[kPlayerCount] = {0, 0};
  for (int p = 0; p < kPlayerCount; ++p) {
    const EndBonuses bonuses = computeEndBonuses(game.players[p].wallMask);
    completeRows[p] = bonuses.rows;
    game.players[p].score = static_cast<uint16_t>(game.players[p].score + bonuses.total());
  }

  if (game.players[0].score > game.players[1].score) {
    game.winner = 0;
  } else if (game.players[1].score > game.players[0].score) {
    game.winner = 1;
  } else if (completeRows[0] > completeRows[1]) {
    game.winner = 0;
  } else if (completeRows[1] > completeRows[0]) {
    game.winner = 1;
  } else {
    game.winner = kWinnerDraw;
  }
  game.phase = static_cast<uint8_t>(Phase::GameOver);
}

void scoreRound(Game& game) {
  for (int p = 0; p < kPlayerCount; ++p) {
    PlayerBoard& board = game.players[p];
    board.lastRoundWallPts = 0;
    board.lastRoundFloorPen = 0;
    board.lastRoundPlacedMask = 0;

    // Official rule: resolve pattern lines from top (row 0) to bottom (row 4),
    // scoring each tile immediately as it lands on the wall.
    for (int r = 0; r < kPatternLines; ++r) {
      if (board.lineCount[r] != r + 1) continue;
      const uint8_t motif = board.lineMotif[r];
      if (motif >= kMotifCount) continue;
      const int col = wallCol(r, motif);
      board.wallMask[r] = static_cast<uint8_t>(board.wallMask[r] | static_cast<uint8_t>(1u << col));
      board.lastRoundPlacedMask = static_cast<uint8_t>(board.lastRoundPlacedMask | static_cast<uint8_t>(1u << r));

      const int pts = wallPlacementScore(board.wallMask, r, col);
      board.score = static_cast<uint16_t>(board.score + pts);
      board.lastRoundWallPts = static_cast<uint8_t>(board.lastRoundWallPts + pts);

      // The other r tiles from this line go to the box lid.
      if (r > 0) {
        game.lid[motif] = static_cast<uint8_t>(game.lid[motif] + r);
      }
      board.lineMotif[r] = kNoMotif;
      board.lineCount[r] = 0;
    }

    const int penalty = floorPenaltyForCount(board.floorCount);
    board.lastRoundFloorPen = static_cast<uint8_t>(penalty);
    if (board.score > static_cast<uint16_t>(penalty)) {
      board.score = static_cast<uint16_t>(board.score - penalty);
    } else {
      board.score = 0;
    }

    for (int i = 0; i < board.floorCount && i < kFloorCap; ++i) {
      const uint8_t tile = board.floorTiles[i];
      if (tile < kMotifCount) {
        game.lid[tile]++;
      }
      board.floorTiles[i] = kNoMotif;
    }
    board.floorCount = 0;
  }

  const bool finished = hasCompleteRow(game.players[0].wallMask) || hasCompleteRow(game.players[1].wallMask);
  if (finished) {
    finalizeEndGame(game);
  } else {
    game.phase = static_cast<uint8_t>(Phase::RoundOver);
    game.turn = game.nextFirstPlayer;
  }
}

}  // namespace

uint32_t nextRng(uint32_t& state) {
  state = state * 1664525u + 1013904223u;
  return state;
}

void newGame(Game& game, const uint32_t seed, const uint8_t firstPlayer) {
  game = Game{};
  game.rng = seed == 0 ? 0x9E3779B9u : seed;
  for (int p = 0; p < kPlayerCount; ++p) {
    for (int r = 0; r < kPatternLines; ++r) {
      game.players[p].lineMotif[r] = kNoMotif;
    }
    for (int i = 0; i < kFloorCap; ++i) {
      game.players[p].floorTiles[i] = kNoMotif;
    }
  }
  for (int m = 0; m < kMotifCount; ++m) {
    game.bag[m] = kTilesPerMotif;
    game.lid[m] = 0;
  }
  game.turn = static_cast<uint8_t>(firstPlayer & 1u);
  game.nextFirstPlayer = game.turn;
  game.round = 1;
  game.phase = static_cast<uint8_t>(Phase::Drafting);
  game.winner = kWinnerNone;
  game.hasLastMove = 0;
  dealFactories(game);
}

int sourceCount(const Game& game, const uint8_t src, const uint8_t motif) {
  if (motif >= kMotifCount) return 0;
  if (src == kSourceCenter) return game.center[motif];
  if (src >= kFactoryCount) return 0;
  int count = 0;
  for (int s = 0; s < kFactorySize; ++s) {
    if (game.factories[src][s] == motif) count++;
  }
  return count;
}

int factoryTileCount(const Game& game, const int factory) {
  if (factory < 0 || factory >= kFactoryCount) return 0;
  int count = 0;
  for (int s = 0; s < kFactorySize; ++s) {
    if (game.factories[factory][s] < kMotifCount) count++;
  }
  return count;
}

int centerTileCount(const Game& game) {
  int total = 0;
  for (int m = 0; m < kMotifCount; ++m) total += game.center[m];
  return total;
}

int bagTileCount(const Game& game) {
  int total = 0;
  for (int m = 0; m < kMotifCount; ++m) total += game.bag[m];
  return total;
}

int lidTileCount(const Game& game) {
  int total = 0;
  for (int m = 0; m < kMotifCount; ++m) total += game.lid[m];
  return total;
}

bool offerEmpty(const Game& game) {
  if (centerTileCount(game) > 0) return false;
  for (int f = 0; f < kFactoryCount; ++f) {
    if (factoryTileCount(game, f) > 0) return false;
  }
  return true;
}

bool canPlaceOnLine(const PlayerBoard& board, const uint8_t motif, const int row) {
  if (motif >= kMotifCount || row < 0 || row >= kPatternLines) return false;
  if (board.wallHasMotif(row, motif)) return false;
  if (board.lineCount[row] >= row + 1) return false;
  if (board.lineCount[row] > 0 && board.lineMotif[row] != motif) return false;
  return true;
}

bool isLegalMove(const Game& game, const Move move) {
  if (game.currentPhase() != Phase::Drafting) return false;
  if (move.src > kSourceCenter || move.motif >= kMotifCount || move.dest > kDestFloor) return false;
  if (sourceCount(game, move.src, move.motif) <= 0) return false;
  if (move.dest == kDestFloor) return true;
  return canPlaceOnLine(game.players[game.turn], move.motif, move.dest);
}

int listLegalMoves(const Game& game, Move* out, const int maxOut) {
  if (game.currentPhase() != Phase::Drafting || maxOut <= 0) return 0;
  const PlayerBoard& board = game.players[game.turn];
  int count = 0;

  for (uint8_t src = 0; src <= kSourceCenter; ++src) {
    for (uint8_t motif = 0; motif < kMotifCount; ++motif) {
      if (sourceCount(game, src, motif) <= 0) continue;
      for (uint8_t dest = 0; dest < kPatternLines; ++dest) {
        if (!canPlaceOnLine(board, motif, dest)) continue;
        if (count < maxOut) out[count] = Move{src, motif, dest};
        count++;
      }
      if (count < maxOut) out[count] = Move{src, motif, kDestFloor};
      count++;
    }
  }
  return count < maxOut ? count : maxOut;
}

int wallPlacementScore(const uint8_t wallMask[kWallSize], const int row, const int col) {
  if (row < 0 || row >= kWallSize || col < 0 || col >= kWallSize) return 0;

  int hRun = 1;
  for (int c = col - 1; c >= 0 && (wallMask[row] & (1u << c)) != 0; --c) hRun++;
  for (int c = col + 1; c < kWallSize && (wallMask[row] & (1u << c)) != 0; ++c) hRun++;

  int vRun = 1;
  for (int r = row - 1; r >= 0 && (wallMask[r] & (1u << col)) != 0; --r) vRun++;
  for (int r = row + 1; r < kWallSize && (wallMask[r] & (1u << col)) != 0; ++r) vRun++;

  if (hRun == 1 && vRun == 1) return 1;
  int score = 0;
  if (hRun > 1) score += hRun;
  if (vRun > 1) score += vRun;
  return score;
}

int floorPenaltyForCount(const int floorCount) {
  int total = 0;
  const int clamped = floorCount < 0 ? 0 : (floorCount > kFloorCap ? kFloorCap : floorCount);
  for (int i = 0; i < clamped; ++i) total += kFloorPenalties[i];
  return total;
}

EndBonuses computeEndBonuses(const uint8_t wallMask[kWallSize]) {
  EndBonuses bonuses;
  for (int r = 0; r < kWallSize; ++r) {
    if ((wallMask[r] & 0x1Fu) == 0x1Fu) bonuses.rows++;
  }
  for (int c = 0; c < kWallSize; ++c) {
    bool full = true;
    for (int r = 0; r < kWallSize; ++r) {
      if ((wallMask[r] & (1u << c)) == 0) {
        full = false;
        break;
      }
    }
    if (full) bonuses.cols++;
  }
  for (int m = 0; m < kMotifCount; ++m) {
    bool full = true;
    for (int r = 0; r < kWallSize; ++r) {
      if ((wallMask[r] & (1u << wallCol(r, m))) == 0) {
        full = false;
        break;
      }
    }
    if (full) bonuses.motifs++;
  }
  return bonuses;
}

bool hasCompleteRow(const uint8_t wallMask[kWallSize]) {
  for (int r = 0; r < kWallSize; ++r) {
    if ((wallMask[r] & 0x1Fu) == 0x1Fu) return true;
  }
  return false;
}

bool applyMove(Game& game, const Move move) {
  if (!isLegalMove(game, move)) return false;

  const uint8_t mover = game.turn;
  PlayerBoard& board = game.players[mover];
  int taken = 0;

  if (move.src < kFactoryCount) {
    for (int s = 0; s < kFactorySize; ++s) {
      const uint8_t tile = game.factories[move.src][s];
      game.factories[move.src][s] = kNoMotif;
      if (tile >= kMotifCount) continue;
      if (tile == move.motif) {
        taken++;
      } else {
        game.center[tile]++;
      }
    }
  } else {
    taken = game.center[move.motif];
    game.center[move.motif] = 0;
    if (game.centerHasFirstPlayer != 0) {
      game.centerHasFirstPlayer = 0;
      game.nextFirstPlayer = mover;
      addToFloor(game, board, kFirstPlayerToken);
    }
  }

  int overflow = taken;
  if (move.dest < kPatternLines) {
    const int cap = move.dest + 1;
    const int space = cap - board.lineCount[move.dest];
    const int placed = taken < space ? taken : space;
    board.lineMotif[move.dest] = move.motif;
    board.lineCount[move.dest] = static_cast<uint8_t>(board.lineCount[move.dest] + placed);
    overflow = taken - placed;
  }

  for (int i = 0; i < overflow; ++i) {
    addToFloor(game, board, move.motif);
  }

  game.hasLastMove = 1;
  game.lastMover = mover;
  game.lastSrc = move.src;
  game.lastMotif = move.motif;
  game.lastDest = move.dest;
  game.lastCount = static_cast<uint8_t>(taken);

  if (offerEmpty(game)) {
    scoreRound(game);
  } else {
    game.turn = static_cast<uint8_t>(mover ^ 1u);
  }
  return true;
}

bool dealNextRound(Game& game) {
  if (game.currentPhase() != Phase::RoundOver) return false;
  if (game.round < 255) game.round++;
  game.turn = game.nextFirstPlayer;
  game.hasLastMove = 0;
  dealFactories(game);

  if (offerEmpty(game)) {
    // Degenerate synthetic position where all 100 tiles are pinned on boards.
    finalizeEndGame(game);
    return true;
  }
  game.phase = static_cast<uint8_t>(Phase::Drafting);
  return true;
}

bool tilesConserved(const Game& game) {
  int counts[kMotifCount] = {0, 0, 0, 0, 0};
  for (int m = 0; m < kMotifCount; ++m) {
    counts[m] += game.bag[m];
    counts[m] += game.lid[m];
    counts[m] += game.center[m];
  }
  for (int f = 0; f < kFactoryCount; ++f) {
    for (int s = 0; s < kFactorySize; ++s) {
      const uint8_t t = game.factories[f][s];
      if (t < kMotifCount) counts[t]++;
    }
  }
  for (int p = 0; p < kPlayerCount; ++p) {
    const PlayerBoard& b = game.players[p];
    for (int r = 0; r < kWallSize; ++r) {
      for (int c = 0; c < kWallSize; ++c) {
        if (b.wallHas(r, c)) counts[wallMotif(r, c)]++;
      }
      if (b.lineCount[r] > 0) {
        if (b.lineMotif[r] >= kMotifCount) return false;
        counts[b.lineMotif[r]] += b.lineCount[r];
      }
    }
    for (int i = 0; i < b.floorCount && i < kFloorCap; ++i) {
      if (b.floorTiles[i] < kMotifCount) counts[b.floorTiles[i]]++;
    }
  }
  for (int m = 0; m < kMotifCount; ++m) {
    if (counts[m] != kTilesPerMotif) return false;
  }
  return true;
}

}  // namespace azul
