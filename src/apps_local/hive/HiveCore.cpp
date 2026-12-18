#include "HiveCore.h"

#include <cstring>

namespace hive {

namespace {

struct OccupiedMap {
  HexCoord hex[kPieceCount];
  uint8_t height[kPieceCount];
  uint8_t topColor[kPieceCount];
  int count = 0;

  int find(const int8_t q, const int8_t r) const {
    for (int i = 0; i < count; ++i) {
      if (hex[i].q == q && hex[i].r == r) return i;
    }
    return -1;
  }

  uint8_t heightAt(const int8_t q, const int8_t r) const {
    const int idx = find(q, r);
    return idx >= 0 ? height[idx] : 0;
  }
};

void buildOccupiedMap(const Game& g, OccupiedMap& map, const uint8_t skipPiece = kNoPiece) {
  map.count = 0;
  int8_t topLevel[kPieceCount];
  for (uint8_t id = 0; id < kPieceCount; ++id) {
    if (id == skipPiece) continue;
    const PiecePos& p = g.pieces[id];
    if (p.level < 0) continue;
    const int idx = map.find(p.q, p.r);
    if (idx < 0) {
      const int n = map.count++;
      map.hex[n] = HexCoord{p.q, p.r};
      map.height[n] = 1;
      map.topColor[n] = pieceColor(id);
      topLevel[n] = p.level;
    } else {
      ++map.height[idx];
      if (p.level > topLevel[idx]) {
        topLevel[idx] = p.level;
        map.topColor[idx] = pieceColor(id);
      }
    }
  }
}

bool areAdjacent(const HexCoord a, const HexCoord b) {
  const int dq = static_cast<int>(b.q) - static_cast<int>(a.q);
  const int dr = static_cast<int>(b.r) - static_cast<int>(a.r);
  for (int d = 0; d < 6; ++d) {
    if (dq == kDirQ[d] && dr == kDirR[d]) return true;
  }
  return false;
}

bool groundCanSlide(const OccupiedMap& map, const HexCoord from, const int dir) {
  const int d1 = (dir + 1) % 6;
  const int d2 = (dir + 5) % 6;
  const bool occ1 = map.heightAt(static_cast<int8_t>(from.q + kDirQ[d1]),
                                 static_cast<int8_t>(from.r + kDirR[d1])) > 0;
  const bool occ2 = map.heightAt(static_cast<int8_t>(from.q + kDirQ[d2]),
                                 static_cast<int8_t>(from.r + kDirR[d2])) > 0;
  // Exactly one shared neighbor occupied: maintains contact with the hive (not 0)
  // and does not squeeze through a gate (not 2).
  return occ1 != occ2;
}

bool addUnique(HexCoord* out, int& count, const int capacity, const HexCoord h) {
  for (int i = 0; i < count; ++i) {
    if (out[i] == h) return false;
  }
  if (count >= capacity) return false;
  out[count++] = h;
  return true;
}

void generatePieceMovesWithMap(const Game& g, const uint8_t pieceId, const OccupiedMap& liftedMap,
                               HexCoord out[kMaxDestinations], int& outCount) {
  outCount = 0;
  const PiecePos& p = g.pieces[pieceId];
  const HexCoord origin{p.q, p.r};
  const Bug bug = pieceBug(pieceId);

  switch (bug) {
    case Bug::Queen: {
      for (int d = 0; d < 6; ++d) {
        const HexCoord dest{static_cast<int8_t>(origin.q + kDirQ[d]), static_cast<int8_t>(origin.r + kDirR[d])};
        if (liftedMap.heightAt(dest.q, dest.r) == 0 && groundCanSlide(liftedMap, origin, d)) {
          addUnique(out, outCount, kMaxDestinations, dest);
        }
      }
      break;
    }

    case Bug::Beetle: {
      const uint8_t originH = static_cast<uint8_t>(p.level);
      for (int d = 0; d < 6; ++d) {
        const HexCoord dest{static_cast<int8_t>(origin.q + kDirQ[d]), static_cast<int8_t>(origin.r + kDirR[d])};
        const uint8_t destH = liftedMap.heightAt(dest.q, dest.r);
        const int d1 = (d + 1) % 6;
        const int d2 = (d + 5) % 6;
        const uint8_t hF1 = liftedMap.heightAt(static_cast<int8_t>(origin.q + kDirQ[d1]),
                                               static_cast<int8_t>(origin.r + kDirR[d1]));
        const uint8_t hF2 = liftedMap.heightAt(static_cast<int8_t>(origin.q + kDirQ[d2]),
                                               static_cast<int8_t>(origin.r + kDirR[d2]));
        if (originH == 0 && destH == 0) {
          if ((hF1 > 0) != (hF2 > 0)) {
            addUnique(out, outCount, kMaxDestinations, dest);
          }
        } else {
          const uint8_t maxH = originH > destH ? originH : destH;
          if (!(hF1 > maxH && hF2 > maxH)) {
            addUnique(out, outCount, kMaxDestinations, dest);
          }
        }
      }
      break;
    }

    case Bug::Grasshopper: {
      for (int d = 0; d < 6; ++d) {
        int8_t cq = static_cast<int8_t>(origin.q + kDirQ[d]);
        int8_t cr = static_cast<int8_t>(origin.r + kDirR[d]);
        if (liftedMap.heightAt(cq, cr) == 0) continue;  // must jump over >= 1 occupied hex
        while (liftedMap.heightAt(cq, cr) > 0) {
          cq = static_cast<int8_t>(cq + kDirQ[d]);
          cr = static_cast<int8_t>(cr + kDirR[d]);
        }
        addUnique(out, outCount, kMaxDestinations, HexCoord{cq, cr});
      }
      break;
    }

    case Bug::Spider: {
      for (int d1 = 0; d1 < 6; ++d1) {
        const HexCoord h1{static_cast<int8_t>(origin.q + kDirQ[d1]), static_cast<int8_t>(origin.r + kDirR[d1])};
        if (liftedMap.heightAt(h1.q, h1.r) != 0 || !groundCanSlide(liftedMap, origin, d1)) continue;

        for (int d2 = 0; d2 < 6; ++d2) {
          const HexCoord h2{static_cast<int8_t>(h1.q + kDirQ[d2]), static_cast<int8_t>(h1.r + kDirR[d2])};
          if (h2 == origin || liftedMap.heightAt(h2.q, h2.r) != 0 || !groundCanSlide(liftedMap, h1, d2)) continue;

          for (int d3 = 0; d3 < 6; ++d3) {
            const HexCoord h3{static_cast<int8_t>(h2.q + kDirQ[d3]), static_cast<int8_t>(h2.r + kDirR[d3])};
            if (h3 == origin || h3 == h1 || liftedMap.heightAt(h3.q, h3.r) != 0 ||
                !groundCanSlide(liftedMap, h2, d3)) {
              continue;
            }
            addUnique(out, outCount, kMaxDestinations, h3);
          }
        }
      }
      break;
    }

    case Bug::Ant: {
      HexCoord queue[kMaxDestinations];
      int head = 0;
      int tail = 0;
      queue[tail++] = origin;
      while (head < tail) {
        const HexCoord cur = queue[head++];
        for (int d = 0; d < 6; ++d) {
          const HexCoord nxt{static_cast<int8_t>(cur.q + kDirQ[d]), static_cast<int8_t>(cur.r + kDirR[d])};
          if (liftedMap.heightAt(nxt.q, nxt.r) != 0 || !groundCanSlide(liftedMap, cur, d)) continue;
          if (addUnique(queue, tail, kMaxDestinations, nxt)) {
            if (outCount < kMaxDestinations) out[outCount++] = nxt;
          }
        }
      }
      break;
    }

    case Bug::Count:
      break;
  }
}

void recenterIfNeeded(Game& g) {
  bool needs = false;
  for (uint8_t id = 0; id < kPieceCount; ++id) {
    if (g.pieces[id].level < 0) continue;
    if (g.pieces[id].q > 48 || g.pieces[id].q < -48 || g.pieces[id].r > 48 || g.pieces[id].r < -48) {
      needs = true;
      break;
    }
  }
  if (!needs) return;

  int8_t minQ = 0, maxQ = 0, minR = 0, maxR = 0;
  if (hiveBounds(g, minQ, maxQ, minR, maxR) == 0) return;
  const int8_t dq = static_cast<int8_t>((static_cast<int>(minQ) + static_cast<int>(maxQ)) / 2);
  const int8_t dr = static_cast<int8_t>((static_cast<int>(minR) + static_cast<int>(maxR)) / 2);
  if (dq == 0 && dr == 0) return;

  for (uint8_t id = 0; id < kPieceCount; ++id) {
    if (g.pieces[id].level < 0) continue;
    g.pieces[id].q = static_cast<int8_t>(g.pieces[id].q - dq);
    g.pieces[id].r = static_cast<int8_t>(g.pieces[id].r - dr);
  }
  if (g.lastPiece != kNoPiece) {
    g.lastFromQ = static_cast<int8_t>(g.lastFromQ - dq);
    g.lastFromR = static_cast<int8_t>(g.lastFromR - dr);
    g.lastToQ = static_cast<int8_t>(g.lastToQ - dq);
    g.lastToR = static_cast<int8_t>(g.lastToR - dr);
  }
}

bool isTopPiece(const Game& g, const uint8_t pieceId) {
  const PiecePos& p = g.pieces[pieceId];
  if (p.level < 0) return false;
  for (uint8_t id = 0; id < kPieceCount; ++id) {
    const PiecePos& o = g.pieces[id];
    if (o.level > p.level && o.q == p.q && o.r == p.r) return false;
  }
  return true;
}

uint32_t fnvMix(uint32_t h, const uint8_t b) {
  h ^= b;
  h *= 16777619u;
  return h;
}

}  // namespace

void reset(Game& g) {
  std::memset(&g, 0, sizeof(Game));
  for (uint8_t id = 0; id < kPieceCount; ++id) {
    g.pieces[id].q = 0;
    g.pieces[id].r = 0;
    g.pieces[id].level = kInReserve;
  }
  g.toMove = kWhite;
  g.winner = kOngoing;
  g.lastPiece = kNoPiece;
  g.lastWasPlace = kMovePass;
}

bool queenPlaced(const Game& g, const uint8_t color) { return g.pieces[queenId(color)].level >= 0; }

uint8_t turnsTaken(const Game& g, const uint8_t color) { return color == kWhite ? g.whiteTurns : g.blackTurns; }

bool mustPlaceQueen(const Game& g, const uint8_t color) {
  return !queenPlaced(g, color) && turnsTaken(g, color) >= 3;
}

int reserveCount(const Game& g, const uint8_t color, const Bug bug) {
  const uint8_t start = color == kWhite ? 0 : kPiecesPerPlayer;
  int count = 0;
  for (uint8_t i = 0; i < kPiecesPerPlayer; ++i) {
    const uint8_t id = static_cast<uint8_t>(start + i);
    if (pieceBug(id) == bug && g.pieces[id].level < 0) ++count;
  }
  return count;
}

uint8_t firstReservePiece(const Game& g, const uint8_t color, const Bug bug) {
  const uint8_t start = color == kWhite ? 0 : kPiecesPerPlayer;
  for (uint8_t i = 0; i < kPiecesPerPlayer; ++i) {
    const uint8_t id = static_cast<uint8_t>(start + i);
    if (pieceBug(id) == bug && g.pieces[id].level < 0) return id;
  }
  return kNoPiece;
}

int placedCount(const Game& g) {
  int n = 0;
  for (uint8_t id = 0; id < kPieceCount; ++id) {
    if (g.pieces[id].level >= 0) ++n;
  }
  return n;
}

int stackHeight(const Game& g, const int8_t q, const int8_t r) {
  int h = 0;
  for (uint8_t id = 0; id < kPieceCount; ++id) {
    if (g.pieces[id].level >= 0 && g.pieces[id].q == q && g.pieces[id].r == r) ++h;
  }
  return h;
}

uint8_t topPieceAt(const Game& g, const int8_t q, const int8_t r) {
  uint8_t top = kNoPiece;
  int8_t bestLevel = -1;
  for (uint8_t id = 0; id < kPieceCount; ++id) {
    const PiecePos& p = g.pieces[id];
    if (p.level > bestLevel && p.q == q && p.r == r) {
      bestLevel = p.level;
      top = id;
    }
  }
  return top;
}

void stackAt(const Game& g, const int8_t q, const int8_t r, StackInfo& out) {
  out = StackInfo{};
  for (uint8_t id = 0; id < kPieceCount; ++id) {
    const PiecePos& p = g.pieces[id];
    if (p.level >= 0 && p.level < kMaxStack && p.q == q && p.r == r) {
      out.pieces[p.level] = id;
      if (p.level + 1 > out.height) out.height = static_cast<uint8_t>(p.level + 1);
    }
  }
}

int queenNeighbors(const Game& g, const uint8_t color) {
  const PiecePos& qPos = g.pieces[queenId(color)];
  if (qPos.level < 0) return 0;
  OccupiedMap map;
  buildOccupiedMap(g, map);
  int count = 0;
  for (int d = 0; d < 6; ++d) {
    const int8_t nq = static_cast<int8_t>(qPos.q + kDirQ[d]);
    const int8_t nr = static_cast<int8_t>(qPos.r + kDirR[d]);
    if (map.heightAt(nq, nr) > 0) ++count;
  }
  return count;
}

bool breaksHive(const Game& g, const uint8_t pieceId) {
  if (pieceId >= kPieceCount) return true;
  const PiecePos& p = g.pieces[pieceId];
  if (p.level < 0) return false;
  if (p.level > 0) return false;  // stacked piece leaves at least one piece at (q, r)
  if (!isTopPiece(g, pieceId)) return true;

  OccupiedMap map;
  buildOccupiedMap(g, map, pieceId);
  if (map.count <= 1) return false;

  bool visited[kPieceCount] = {};
  int queue[kPieceCount];
  int head = 0;
  int tail = 0;
  visited[0] = true;
  queue[tail++] = 0;
  while (head < tail) {
    const int u = queue[head++];
    for (int v = 0; v < map.count; ++v) {
      if (!visited[v] && areAdjacent(map.hex[u], map.hex[v])) {
        visited[v] = true;
        queue[tail++] = v;
      }
    }
  }
  return tail != map.count;
}

void articulationHexes(const Game& g, HexCoord hexes[kPieceCount], int& hexCount, uint32_t& artMask) {
  OccupiedMap map;
  buildOccupiedMap(g, map);
  hexCount = map.count;
  artMask = 0;
  for (int i = 0; i < hexCount; ++i) hexes[i] = map.hex[i];
  if (hexCount <= 2) return;

  // Build compact neighbor bitmask for each occupied hex (at most 22 vertices).
  uint32_t adj[kPieceCount] = {};
  for (int i = 0; i < hexCount; ++i) {
    for (int j = i + 1; j < hexCount; ++j) {
      if (areAdjacent(hexes[i], hexes[j])) {
        adj[i] |= (1u << j);
        adj[j] |= (1u << i);
      }
    }
  }

  // Iterative Tarjan DFS to keep stack usage tiny and constant on ESP32.
  int8_t disc[kPieceCount];
  int8_t low[kPieceCount];
  int8_t parent[kPieceCount];
  int8_t childCount[kPieceCount];
  int8_t nextNbr[kPieceCount];
  for (int i = 0; i < hexCount; ++i) {
    disc[i] = -1;
    low[i] = 0;
    parent[i] = -1;
    childCount[i] = 0;
    nextNbr[i] = 0;
  }

  int8_t stack[kPieceCount];
  int sp = 0;
  int8_t timer = 0;

  disc[0] = low[0] = timer++;
  stack[sp++] = 0;

  while (sp > 0) {
    const int u = stack[sp - 1];
    int v = -1;
    while (nextNbr[u] < hexCount) {
      const int cand = nextNbr[u]++;
      if ((adj[u] & (1u << cand)) != 0) {
        v = cand;
        break;
      }
    }
    if (v >= 0) {
      if (disc[v] == -1) {
        parent[v] = static_cast<int8_t>(u);
        ++childCount[u];
        disc[v] = low[v] = timer++;
        stack[sp++] = static_cast<int8_t>(v);
      } else if (v != parent[u]) {
        if (disc[v] < low[u]) low[u] = disc[v];
      }
    } else {
      --sp;
      const int p = parent[u];
      if (p >= 0) {
        if (low[u] < low[p]) low[p] = low[u];
        if (parent[p] >= 0 && low[u] >= disc[p]) {
          artMask |= (1u << p);
        }
      } else if (childCount[u] > 1) {
        artMask |= (1u << u);
      }
    }
  }
}

int generatePlacements(const Game& g, const uint8_t color, HexCoord out[kMaxDestinations]) {
  if (over(g)) return 0;

  OccupiedMap map;
  buildOccupiedMap(g, map);

  // Turn 1 (ply 0): first piece always placed at origin (0, 0).
  if (map.count == 0) {
    out[0] = HexCoord{0, 0};
    return 1;
  }

  // Turn 2 (ply 1): second piece placed adjacent to the single existing piece.
  if (map.count == 1) {
    const HexCoord first = map.hex[0];
    for (int d = 0; d < 6; ++d) {
      out[d] = HexCoord{static_cast<int8_t>(first.q + kDirQ[d]), static_cast<int8_t>(first.r + kDirR[d])};
    }
    return 6;
  }

  // Turn 3+: empty hex touching >= 1 friendly top piece and 0 enemy top pieces.
  int count = 0;
  for (int i = 0; i < map.count; ++i) {
    if (map.topColor[i] != color) continue;
    for (int d = 0; d < 6; ++d) {
      const HexCoord cand{static_cast<int8_t>(map.hex[i].q + kDirQ[d]), static_cast<int8_t>(map.hex[i].r + kDirR[d])};
      if (map.heightAt(cand.q, cand.r) > 0) continue;

      bool touchesEnemy = false;
      for (int nd = 0; nd < 6; ++nd) {
        const int nIdx = map.find(static_cast<int8_t>(cand.q + kDirQ[nd]), static_cast<int8_t>(cand.r + kDirR[nd]));
        if (nIdx >= 0 && map.topColor[nIdx] != color) {
          touchesEnemy = true;
          break;
        }
      }
      if (!touchesEnemy) {
        addUnique(out, count, kMaxDestinations, cand);
      }
    }
  }
  return count;
}

int generatePieceMoves(const Game& g, const uint8_t pieceId, HexCoord out[kMaxDestinations]) {
  if (over(g) || pieceId >= kPieceCount) return 0;
  const PiecePos& p = g.pieces[pieceId];
  if (p.level < 0) return 0;
  const uint8_t color = pieceColor(pieceId);
  if (!queenPlaced(g, color)) return 0;
  if (!isTopPiece(g, pieceId)) return 0;
  if (p.level == 0 && breaksHive(g, pieceId)) return 0;

  OccupiedMap liftedMap;
  buildOccupiedMap(g, liftedMap, pieceId);
  int count = 0;
  generatePieceMovesWithMap(g, pieceId, liftedMap, out, count);
  return count;
}

int generateMoves(const Game& g, Move out[kMaxMoves]) {
  if (over(g)) return 0;
  const uint8_t color = g.toMove;
  int moveCount = 0;

  // 1. Placements from reserve.
  const bool forceQueen = mustPlaceQueen(g, color);
  HexCoord placeHexes[kMaxDestinations];
  const int placeCount = generatePlacements(g, color, placeHexes);
  if (placeCount > 0) {
    for (int b = 0; b < static_cast<int>(Bug::Count); ++b) {
      const Bug bug = static_cast<Bug>(b);
      if (forceQueen && bug != Bug::Queen) continue;
      const uint8_t pieceId = firstReservePiece(g, color, bug);
      if (pieceId == kNoPiece) continue;
      for (int i = 0; i < placeCount && moveCount < kMaxMoves; ++i) {
        out[moveCount++] = Move::place(pieceId, placeHexes[i].q, placeHexes[i].r);
      }
    }
  }

  // 2. Movements on the board (only allowed once own Queen is placed).
  if (!forceQueen && queenPlaced(g, color)) {
    HexCoord hexes[kPieceCount];
    int hexCount = 0;
    uint32_t artMask = 0;
    articulationHexes(g, hexes, hexCount, artMask);

    const uint8_t start = color == kWhite ? 0 : kPiecesPerPlayer;
    HexCoord dests[kMaxDestinations];
    for (uint8_t i = 0; i < kPiecesPerPlayer; ++i) {
      const uint8_t pieceId = static_cast<uint8_t>(start + i);
      const PiecePos& p = g.pieces[pieceId];
      if (p.level < 0) continue;
      if (!isTopPiece(g, pieceId)) continue;

      if (p.level == 0) {
        // Check Tarjan articulation mask in O(hexCount) instead of a full BFS.
        int hIdx = -1;
        for (int k = 0; k < hexCount; ++k) {
          if (hexes[k].q == p.q && hexes[k].r == p.r) {
            hIdx = k;
            break;
          }
        }
        if (hIdx >= 0 && (artMask & (1u << hIdx)) != 0) continue;
      }

      OccupiedMap liftedMap;
      buildOccupiedMap(g, liftedMap, pieceId);
      int destCount = 0;
      generatePieceMovesWithMap(g, pieceId, liftedMap, dests, destCount);
      for (int d = 0; d < destCount && moveCount < kMaxMoves; ++d) {
        out[moveCount++] = Move::slide(pieceId, dests[d].q, dests[d].r);
      }
    }
  }

  // 3. Forced pass only when zero legal moves exist.
  if (moveCount == 0) {
    out[moveCount++] = Move::pass();
  }
  return moveCount;
}

bool hasNonPassMove(const Game& g) {
  if (over(g)) return false;
  const uint8_t color = g.toMove;
  const bool forceQueen = mustPlaceQueen(g, color);

  HexCoord hexes[kMaxDestinations];
  if (generatePlacements(g, color, hexes) > 0) {
    for (int b = 0; b < static_cast<int>(Bug::Count); ++b) {
      const Bug bug = static_cast<Bug>(b);
      if (forceQueen && bug != Bug::Queen) continue;
      if (firstReservePiece(g, color, bug) != kNoPiece) return true;
    }
  }

  if (!forceQueen && queenPlaced(g, color)) {
    const uint8_t start = color == kWhite ? 0 : kPiecesPerPlayer;
    for (uint8_t i = 0; i < kPiecesPerPlayer; ++i) {
      const uint8_t pieceId = static_cast<uint8_t>(start + i);
      if (generatePieceMoves(g, pieceId, hexes) > 0) return true;
    }
  }
  return false;
}

bool isLegalMove(const Game& g, const Move& m) {
  if (over(g)) return false;
  const uint8_t color = g.toMove;

  if (m.isPlace == kMovePass) {
    return !hasNonPassMove(g);
  }

  if (m.piece >= kPieceCount || pieceColor(m.piece) != color) return false;

  if (m.isPlace == kMovePlace) {
    if (g.pieces[m.piece].level >= 0) return false;
    if (mustPlaceQueen(g, color) && pieceBug(m.piece) != Bug::Queen) return false;
    HexCoord hexes[kMaxDestinations];
    const int n = generatePlacements(g, color, hexes);
    for (int i = 0; i < n; ++i) {
      if (hexes[i].q == m.toQ && hexes[i].r == m.toR) return true;
    }
    return false;
  }

  if (m.isPlace == kMoveSlide) {
    if (mustPlaceQueen(g, color)) return false;
    HexCoord dests[kMaxDestinations];
    const int n = generatePieceMoves(g, m.piece, dests);
    for (int i = 0; i < n; ++i) {
      if (dests[i].q == m.toQ && dests[i].r == m.toR) return true;
    }
    return false;
  }

  return false;
}

void applyUnchecked(Game& g, const Move& m) {
  const bool prevWasPass = (g.ply > 0 && g.lastWasPlace == kMovePass);
  const uint8_t mover = g.toMove;

  if (m.isPlace == kMovePass) {
    g.lastPiece = kNoPiece;
    g.lastWasPlace = kMovePass;
    g.lastFromQ = 0;
    g.lastFromR = 0;
    g.lastToQ = 0;
    g.lastToR = 0;
  } else if (m.isPlace == kMovePlace) {
    g.pieces[m.piece].q = m.toQ;
    g.pieces[m.piece].r = m.toR;
    g.pieces[m.piece].level = 0;
    g.lastFromQ = m.toQ;
    g.lastFromR = m.toR;
    g.lastToQ = m.toQ;
    g.lastToR = m.toR;
    g.lastPiece = m.piece;
    g.lastWasPlace = kMovePlace;
    // Pieces are never removed in Hive, so no pre-placement position can ever recur.
    g.historyCount = 0;
    g.historyHead = 0;
  } else {
    const int8_t fromQ = g.pieces[m.piece].q;
    const int8_t fromR = g.pieces[m.piece].r;
    const int destH = stackHeight(g, m.toQ, m.toR);
    g.pieces[m.piece].q = m.toQ;
    g.pieces[m.piece].r = m.toR;
    g.pieces[m.piece].level = static_cast<int8_t>(destH);
    g.lastFromQ = fromQ;
    g.lastFromR = fromR;
    g.lastToQ = m.toQ;
    g.lastToR = m.toR;
    g.lastPiece = m.piece;
    g.lastWasPlace = kMoveSlide;
  }

  if (mover == kWhite) {
    if (g.whiteTurns < 255) ++g.whiteTurns;
  } else {
    if (g.blackTurns < 255) ++g.blackTurns;
  }
  ++g.ply;
  g.toMove = other(mover);

  recenterIfNeeded(g);

  // Check Queen surround (simultaneous surround = Draw).
  const bool whiteLost = queenPlaced(g, kWhite) && queenNeighbors(g, kWhite) == 6;
  const bool blackLost = queenPlaced(g, kBlack) && queenNeighbors(g, kBlack) == 6;
  if (whiteLost && blackLost) {
    g.winner = kDraw;
    return;
  }
  if (blackLost) {
    g.winner = kWhite;
    return;
  }
  if (whiteLost) {
    g.winner = kBlack;
    return;
  }

  // Two consecutive forced passes mean neither player can move -> Draw.
  if (m.isPlace == kMovePass && prevWasPass) {
    g.winner = kDraw;
    return;
  }

  // Threefold repetition check (only possible once placements stop).
  const uint32_t h = positionHash(g);
  int matches = 0;
  for (uint8_t i = 0; i < g.historyCount; ++i) {
    if (g.history[i] == h) ++matches;
  }
  if (matches >= 2) {
    g.winner = kDraw;
    return;
  }
  g.history[g.historyHead] = h;
  g.historyHead = static_cast<uint8_t>((g.historyHead + 1) % kRepetitionHistory);
  if (g.historyCount < kRepetitionHistory) ++g.historyCount;
}

bool applyMove(Game& g, const Move& m) {
  if (!isLegalMove(g, m)) return false;
  applyUnchecked(g, m);
  return true;
}

uint32_t positionHash(const Game& g) {
  int8_t minQ = 0, maxQ = 0, minR = 0, maxR = 0;
  const int placed = hiveBounds(g, minQ, maxQ, minR, maxR);

  // Canonical tuple per placed piece so identical bugs of the same color hash
  // identically and rigid translations of the whole hive hash identically.
  struct Entry {
    int8_t rq;
    int8_t rr;
    int8_t level;
    uint8_t tag;  // (color << 3) | bug
  };
  Entry entries[kPieceCount];
  int n = 0;
  for (uint8_t id = 0; id < kPieceCount; ++id) {
    const PiecePos& p = g.pieces[id];
    if (p.level < 0) continue;
    entries[n].rq = static_cast<int8_t>(p.q - minQ);
    entries[n].rr = static_cast<int8_t>(p.r - minR);
    entries[n].level = p.level;
    entries[n].tag = static_cast<uint8_t>((pieceColor(id) << 3) | static_cast<uint8_t>(pieceBug(id)));
    ++n;
  }

  // Insertion sort (n <= 22).
  for (int i = 1; i < n; ++i) {
    const Entry key = entries[i];
    int j = i - 1;
    while (j >= 0) {
      const Entry& e = entries[j];
      const bool greater = (e.rq > key.rq) ||
                           (e.rq == key.rq && (e.rr > key.rr ||
                                               (e.rr == key.rr && (e.level > key.level ||
                                                                   (e.level == key.level && e.tag > key.tag)))));
      if (!greater) break;
      entries[j + 1] = entries[j];
      --j;
    }
    entries[j + 1] = key;
  }

  uint32_t h = 2166136261u;
  h = fnvMix(h, g.toMove);
  h = fnvMix(h, static_cast<uint8_t>(placed));
  h = fnvMix(h, mustPlaceQueen(g, kWhite) ? 1u : 0u);
  h = fnvMix(h, mustPlaceQueen(g, kBlack) ? 1u : 0u);
  for (int i = 0; i < n; ++i) {
    h = fnvMix(h, static_cast<uint8_t>(entries[i].rq));
    h = fnvMix(h, static_cast<uint8_t>(entries[i].rr));
    h = fnvMix(h, static_cast<uint8_t>(entries[i].level));
    h = fnvMix(h, entries[i].tag);
  }
  return h;
}

int hiveBounds(const Game& g, int8_t& minQ, int8_t& maxQ, int8_t& minR, int8_t& maxR) {
  int count = 0;
  for (uint8_t id = 0; id < kPieceCount; ++id) {
    const PiecePos& p = g.pieces[id];
    if (p.level < 0) continue;
    if (count == 0) {
      minQ = maxQ = p.q;
      minR = maxR = p.r;
    } else {
      if (p.q < minQ) minQ = p.q;
      if (p.q > maxQ) maxQ = p.q;
      if (p.r < minR) minR = p.r;
      if (p.r > maxR) maxR = p.r;
    }
    ++count;
  }
  if (count == 0) {
    minQ = maxQ = minR = maxR = 0;
  }
  return count;
}

}  // namespace hive
