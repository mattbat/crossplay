// Comprehensive freestanding tests for HiveCore, HiveAi, and HiveSave.

#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "HiveAi.h"
#include "HiveCore.h"
#include "HiveSave.h"

namespace {

int checksRun = 0;
int checksFailed = 0;

void check(const bool cond, const char* expr, const int line) {
  ++checksRun;
  if (cond) return;
  ++checksFailed;
  std::printf("FAIL test_hive.cpp:%d  %s\n", line, expr);
}

#define CHECK(expr) check((expr), #expr, __LINE__)

bool containsHex(const hive::HexCoord* list, const int count, const int8_t q, const int8_t r) {
  for (int i = 0; i < count; ++i) {
    if (list[i].q == q && list[i].r == r) return true;
  }
  return false;
}

bool isHiveConnected(const hive::Game& g) {
  hive::HexCoord hexes[hive::kPieceCount];
  int n = 0;
  for (uint8_t id = 0; id < hive::kPieceCount; ++id) {
    if (g.pieces[id].level < 0) continue;
    bool seen = false;
    for (int i = 0; i < n; ++i) {
      if (hexes[i].q == g.pieces[id].q && hexes[i].r == g.pieces[id].r) {
        seen = true;
        break;
      }
    }
    if (!seen) hexes[n++] = hive::HexCoord{g.pieces[id].q, g.pieces[id].r};
  }
  if (n <= 1) return true;

  bool vis[hive::kPieceCount] = {};
  int q[hive::kPieceCount];
  int head = 0, tail = 0;
  vis[0] = true;
  q[tail++] = 0;
  while (head < tail) {
    const int u = q[head++];
    for (int v = 0; v < n; ++v) {
      if (!vis[v] && hive::hexDist(hexes[u].q, hexes[u].r, hexes[v].q, hexes[v].r) == 1) {
        vis[v] = true;
        q[tail++] = v;
      }
    }
  }
  return tail == n;
}

// Helper to place a specific piece directly on the board for rule unit tests.
void putPiece(hive::Game& g, const uint8_t pieceId, const int8_t q, const int8_t r) {
  const int h = hive::stackHeight(g, q, r);
  g.pieces[pieceId] = hive::PiecePos{q, r, static_cast<int8_t>(h)};
}

void testPieceInventoryAndWireInvariants() {
  hive::Game g;
  hive::reset(g);

  CHECK(sizeof(hive::Game) <= 192);
  CHECK(std::is_trivially_copyable<hive::Game>::value);
  CHECK(std::has_unique_object_representations<hive::Game>::value);
  CHECK(!hive::over(g));
  CHECK(g.toMove == hive::kWhite);

  for (uint8_t c = 0; c < 2; ++c) {
    CHECK(hive::reserveCount(g, c, hive::Bug::Queen) == 1);
    CHECK(hive::reserveCount(g, c, hive::Bug::Beetle) == 2);
    CHECK(hive::reserveCount(g, c, hive::Bug::Grasshopper) == 3);
    CHECK(hive::reserveCount(g, c, hive::Bug::Spider) == 2);
    CHECK(hive::reserveCount(g, c, hive::Bug::Ant) == 3);
  }
}

void testOpeningPlacementsAndQueenByTurn4() {
  hive::Game g;
  hive::reset(g);

  // Ply 0: White places only at (0,0), 5 distinct bug types -> 5 moves.
  hive::Move moves[hive::kMaxMoves];
  int n = hive::generateMoves(g, moves);
  CHECK(n == 5);
  CHECK(hive::applyMove(g, hive::Move::place(hive::firstReservePiece(g, hive::kWhite, hive::Bug::Ant), 0, 0)));
  CHECK(g.toMove == hive::kBlack);
  CHECK(g.whiteTurns == 1);

  // Ply 1: Black places adjacent to (0,0) on any of 6 hexes (5 bug types * 6 = 30 moves).
  n = hive::generateMoves(g, moves);
  CHECK(n == 30);
  CHECK(!hive::applyMove(g, hive::Move::place(hive::firstReservePiece(g, hive::kBlack, hive::Bug::Ant), 2, 0)));
  CHECK(hive::applyMove(g, hive::Move::place(hive::firstReservePiece(g, hive::kBlack, hive::Bug::Ant), 1, 0)));

  // Turn 2 White: cannot touch Black at (1,0), only hexes touching White (0,0) alone.
  hive::HexCoord places[hive::kMaxDestinations];
  int pn = hive::generatePlacements(g, hive::kWhite, places);
  CHECK(pn == 3);  // (-1,0), (-1,1), (0,1) -- wait: (0,-1) & (1,-1) touch (1,0)! Let's check:
  // Neighbors of (0,0): (1,0)[B], (1,-1)[touches B], (0,-1)[does NOT touch (1,0): dist((0,-1),(1,0))=2? Wait:
  // (0,-1) to (1,0): dq=+1, dr=+1, ds=-2 -> dist=2! Wait: (1,-1) touches (1,0) and (0,1) touches (1,0)!
  // Neighbors of (0,0) touching (1,0): (1,-1) [diff (0,-1)] and (0,1) [diff (-1,+1)].
  // So 3 hexes do NOT touch (1,0): (0,-1), (-1,0), (-1,1)!
  CHECK(containsHex(places, pn, 0, -1));
  CHECK(containsHex(places, pn, -1, 0));
  CHECK(containsHex(places, pn, -1, 1));
  CHECK(!containsHex(places, pn, 1, -1));
  CHECK(!containsHex(places, pn, 0, 1));

  // White cannot move its Ant before placing its Queen.
  hive::HexCoord dests[hive::kMaxDestinations];
  CHECK(hive::generatePieceMoves(g, 8, dests) == 0);

  // White places Spider on turn 2, Black places Queen on turn 2.
  CHECK(hive::applyMove(g, hive::Move::place(hive::firstReservePiece(g, hive::kWhite, hive::Bug::Spider), -1, 0)));
  CHECK(hive::applyMove(g, hive::Move::place(hive::kBlackQueen, 2, 0)));
  // White places Grasshopper on turn 3, Black places Beetle on turn 3.
  CHECK(hive::applyMove(g, hive::Move::place(hive::firstReservePiece(g, hive::kWhite, hive::Bug::Grasshopper), -2, 0)));
  CHECK(hive::applyMove(g, hive::Move::place(hive::firstReservePiece(g, hive::kBlack, hive::Bug::Beetle), 3, 0)));

  // Now White's Turn 4 (whiteTurns == 3) and White Queen still unplaced -> MUST place Queen!
  CHECK(hive::mustPlaceQueen(g, hive::kWhite));
  n = hive::generateMoves(g, moves);
  CHECK(n > 0);
  for (int i = 0; i < n; ++i) {
    CHECK(moves[i].isPlace == hive::kMovePlace);
    CHECK(moves[i].piece == hive::kWhiteQueen);
  }
  // Attempting to place an Ant on turn 4 is rejected.
  CHECK(!hive::applyMove(g, hive::Move::place(hive::firstReservePiece(g, hive::kWhite, hive::Bug::Ant), -3, 0)));
  // Placing Queen succeeds and unlocks White board moves on next turn.
  CHECK(hive::applyMove(g, hive::Move::place(hive::kWhiteQueen, -3, 0)));
  CHECK(!hive::mustPlaceQueen(g, hive::kWhite));
  CHECK(hive::queenPlaced(g, hive::kWhite));
}

void testOneHiveArticulationPoints() {
  // 1. Straight chain of 3: (-1,0) - (0,0) - (1,0). Middle is pinned, ends are free.
  hive::Game g;
  hive::reset(g);
  putPiece(g, hive::kWhiteQueen, -1, 0);
  putPiece(g, 8, 0, 0);   // White Ant (bridge)
  putPiece(g, hive::kBlackQueen, 1, 0);

  CHECK(!hive::breaksHive(g, hive::kWhiteQueen));
  CHECK(hive::breaksHive(g, 8));
  CHECK(!hive::breaksHive(g, hive::kBlackQueen));

  // Verify Tarjan matches BFS.
  hive::HexCoord hexes[hive::kPieceCount];
  int hexCount = 0;
  uint32_t artMask = 0;
  hive::articulationHexes(g, hexes, hexCount, artMask);
  CHECK(hexCount == 3);
  for (int i = 0; i < hexCount; ++i) {
    const uint8_t top = hive::topPieceAt(g, hexes[i].q, hexes[i].r);
    CHECK(((artMask & (1u << i)) != 0) == hive::breaksHive(g, top));
  }

  // White Ant at (0,0) has 0 legal moves because lifting it splits the hive.
  hive::HexCoord dests[hive::kMaxDestinations];
  CHECK(hive::generatePieceMoves(g, 8, dests) == 0);

  // 2. Stack a White Beetle ON TOP of the bridge at (0,0): lifting the Beetle
  //    leaves the Ant underneath, so it NEVER breaks the hive!
  putPiece(g, 1, 0, 0);  // White Beetle at level 1 on (0,0)
  CHECK(!hive::breaksHive(g, 1));
  CHECK(hive::generatePieceMoves(g, 1, dests) == 6);  // can move to all 6 neighbors!

  // 3. Closed ring of 6 pieces around (0,0): NO articulation points!
  hive::Game ring;
  hive::reset(ring);
  putPiece(ring, hive::kWhiteQueen, 1, 0);
  putPiece(ring, 8, 1, -1);
  putPiece(ring, 9, 0, -1);
  putPiece(ring, hive::kBlackQueen, -1, 0);
  putPiece(ring, 19, -1, 1);
  putPiece(ring, 20, 0, 1);

  hive::articulationHexes(ring, hexes, hexCount, artMask);
  CHECK(hexCount == 6);
  CHECK(artMask == 0);
  for (int i = 0; i < 6; ++i) {
    const uint8_t top = hive::topPieceAt(ring, hexes[i].q, hexes[i].r);
    CHECK(!hive::breaksHive(ring, top));
  }
}

void testGateRuleGroundAndElevated() {
  // Build a ring of 5 pieces around (0,0), leaving only (1,0) empty so (0,0) is
  // gated at (1,0) by flanks (1,-1) and (0,1).
  hive::Game g;
  hive::reset(g);
  putPiece(g, hive::kWhiteQueen, 0, 0);  // inside the pocket
  putPiece(g, 8, 1, -1);                 // flank 1 of (0,0)->(1,0)
  putPiece(g, 9, 0, -1);
  putPiece(g, hive::kBlackQueen, -1, 0);
  putPiece(g, 19, -1, 1);
  putPiece(g, 20, 0, 1);                 // flank 2 of (0,0)->(1,0)

  // White Queen at (0,0) CANNOT squeeze out to (1,0) because both flanks (1,-1) and (0,1) are occupied!
  hive::HexCoord dests[hive::kMaxDestinations];
  CHECK(hive::generatePieceMoves(g, hive::kWhiteQueen, dests) == 0);

  // Replace White Queen inside pocket with White Ant? Put White Queen outside and Ant inside:
  hive::Game gAnt;
  hive::reset(gAnt);
  putPiece(gAnt, 8, 0, 0);                // White Ant inside pocket
  putPiece(gAnt, hive::kWhiteQueen, 1, -1);
  putPiece(gAnt, 9, 0, -1);
  putPiece(gAnt, hive::kBlackQueen, -1, 0);
  putPiece(gAnt, 19, -1, 1);
  putPiece(gAnt, 20, 0, 1);
  CHECK(hive::generatePieceMoves(gAnt, 8, dests) == 0);  // Ant trapped by gate!

  // Grasshopper inside pocket CAN jump out over occupied hexes!
  hive::Game gHop;
  hive::reset(gHop);
  putPiece(gHop, 3, 0, 0);                // White Grasshopper inside pocket
  putPiece(gHop, hive::kWhiteQueen, 1, -1);
  putPiece(gHop, 9, 0, -1);
  putPiece(gHop, hive::kBlackQueen, -1, 0);
  putPiece(gHop, 19, -1, 1);
  putPiece(gHop, 20, 0, 1);
  const int hn = hive::generatePieceMoves(gHop, 3, dests);
  CHECK(hn == 5);  // Jumps in all 5 occupied directions, NOT toward empty (1,0)!
  CHECK(!containsHex(dests, hn, 1, 0));
  CHECK(containsHex(dests, hn, 2, -2));
  CHECK(containsHex(dests, hn, 0, -2));
  CHECK(containsHex(dests, hn, -2, 0));
  CHECK(containsHex(dests, hn, -2, 2));
  CHECK(containsHex(dests, hn, 0, 2));

  // Ground Beetle at (0,0) CANNOT slide to empty (1,0) through the gate,
  // but CAN climb onto all 5 occupied height-1 neighbors!
  hive::Game gBeetle;
  hive::reset(gBeetle);
  putPiece(gBeetle, 1, 0, 0);  // White Beetle
  putPiece(gBeetle, hive::kWhiteQueen, 1, -1);
  putPiece(gBeetle, 9, 0, -1);
  putPiece(gBeetle, hive::kBlackQueen, -1, 0);
  putPiece(gBeetle, 19, -1, 1);
  putPiece(gBeetle, 20, 0, 1);
  int bn = hive::generatePieceMoves(gBeetle, 1, dests);
  CHECK(bn == 5);
  CHECK(!containsHex(dests, bn, 1, 0));
  CHECK(containsHex(dests, bn, 1, -1));

  // Elevated Gate Rule: Put height-2 stacks on BOTH flanks (1,-1) and (0,1),
  // and put a level-1 Beetle at (0,0) (on top of a ground piece).
  // Moving from (0,0) level 1 to empty (1,0) level 0 has max(1, 0) = 1, while
  // both flanks have height 2 > 1 -> BLOCKED by elevated gate!
  hive::Game gElev;
  hive::reset(gElev);
  putPiece(gElev, hive::kWhiteQueen, 0, 0);  // level 0
  putPiece(gElev, 1, 0, 0);                  // White Beetle at level 1
  putPiece(gElev, 8, 1, -1);                 // flank 1 height 1
  putPiece(gElev, 2, 1, -1);                 // flank 1 height 2 (White Beetle 2)
  putPiece(gElev, hive::kBlackQueen, 0, 1);  // flank 2 height 1
  putPiece(gElev, 12, 0, 1);                 // flank 2 height 2 (Black Beetle 1)

  bn = hive::generatePieceMoves(gElev, 1, dests);
  CHECK(!containsHex(dests, bn, 1, 0));      // blocked by height-2 flanks!
  CHECK(containsHex(dests, bn, 1, -1));      // CAN climb onto height-2 flank itself
  CHECK(containsHex(dests, bn, 0, 1));       // CAN climb onto other height-2 flank
  CHECK(containsHex(dests, bn, 0, -1));      // CAN drop down open side (flanks: 2 and 0)

  // Also test climbing from level 0 onto height-1 piece between two height-2 flanks: BLOCKED!
  hive::Game gElevClimb;
  hive::reset(gElevClimb);
  putPiece(gElevClimb, 1, 0, 0);                 // White Beetle at level 0
  putPiece(gElevClimb, hive::kWhiteQueen, 1, 0); // target height 1
  putPiece(gElevClimb, 8, 1, -1);
  putPiece(gElevClimb, 2, 1, -1);                // flank 1 height 2
  putPiece(gElevClimb, hive::kBlackQueen, 0, 1);
  putPiece(gElevClimb, 12, 0, 1);                // flank 2 height 2
  bn = hive::generatePieceMoves(gElevClimb, 1, dests);
  CHECK(!containsHex(dests, bn, 1, 0));          // max(0,1)=1 < min(2,2)=2 -> BLOCKED!

  // Now add a 3rd piece to (1,0) making target height 2? Wait: only 4 beetles total,
  // put Black Beetle 2 on (1,0) so target height = 2: max(0,2) = 2, flanks = 2 -> NOT > 2 -> ALLOWED!
  putPiece(gElevClimb, 13, 1, 0);
  bn = hive::generatePieceMoves(gElevClimb, 1, dests);
  CHECK(containsHex(dests, bn, 1, 0));
}

void testGroundSlideContinuityNoGapJumping() {
  // C-shaped hive with a 1-hex gap between two prongs:
  // Prong 1 at (0,0), bridge (-1,0) - (-1,1) - (0,1), Prong 2 at (1,0)? Wait: (0,0) and (1,0) are adjacent.
  // Let's make a true 1-hex gap:
  // (0,0)[WQ] - (-1,0)[A] - (-1,1)[BQ] - (-1,2)[BA] - (0,2)[BS] - (1,1)[BG]
  // Wait: check distance between (0,0) and (1,1): dq=1, dr=1 -> dist=2!
  // Let's put an Ant at (1,0) (adjacent to (0,0) and (1,1)): wait, (1,0) touches both!
  // Better: Ant at (1,-1) (adjacent to (0,0)), gap at (2,-1)?
  // Let's construct exact 0-flank step:
  // From A=(1,-1) to B=(2,-1): flanks are (2,-2) and (1,0).
  // Put hive on (0,0)-(0,1)-(1,1)-(2,0)-(3,-1) so A=(1,-1) touches (0,0) and B=(2,-1) touches (2,0),
  // while BOTH flanks (2,-2) and (1,0) are EMPTY!
  hive::Game g;
  hive::reset(g);
  putPiece(g, hive::kWhiteQueen, 0, 0);
  putPiece(g, 8, 1, -1);                 // White Ant at A=(1,-1)
  putPiece(g, 9, 0, 1);
  putPiece(g, hive::kBlackQueen, 1, 1);
  putPiece(g, 19, 2, 0);                 // touches B=(2,-1)
  // Note: (1,0) is empty and (2,-2) is empty!
  // Can White Queen at (0,0) step? Wait, let's check White Queen at (1,-1) stepping to (2,-1)!
  hive::Game gQ;
  hive::reset(gQ);
  putPiece(gQ, 8, 0, 0);
  putPiece(gQ, hive::kWhiteQueen, 1, -1);  // Queen at A=(1,-1)
  putPiece(gQ, 9, 0, 1);
  putPiece(gQ, hive::kBlackQueen, 1, 1);
  putPiece(gQ, 19, 2, 0);
  hive::HexCoord dests[hive::kMaxDestinations];
  const int qn = hive::generatePieceMoves(gQ, hive::kWhiteQueen, dests);
  CHECK(!containsHex(dests, qn, 2, -1));  // CANNOT jump 0-flank gap!
  CHECK(containsHex(dests, qn, 0, -1));   // CAN slide along (0,0)
  CHECK(containsHex(dests, qn, 1, 0));    // CAN slide along (0,0) into the bay
}

void testSpiderAndAntMovement() {
  // 2-piece line: White Queen at (0,0), Black Queen at (1,0), White Spider at (-1,0).
  // Lifting Spider leaves 2 hexes: (0,0) and (1,0).
  // Perimeter around {(0,0), (1,0)} has 8 empty hexes in a loop:
  // (-1,0) [origin], (0,-1), (1,-1), (2,-1), (2,0), (1,1), (0,1), (-1,1).
  // Exact 3 steps clockwise from (-1,0): (0,-1) -> (1,-1) -> (2,-1).
  // Exact 3 steps counter-clockwise from (-1,0): (-1,1) -> (0,1) -> (1,1).
  hive::Game g;
  hive::reset(g);
  putPiece(g, hive::kWhiteQueen, 0, 0);
  putPiece(g, hive::kBlackQueen, 1, 0);
  putPiece(g, 6, -1, 0);  // White Spider

  hive::HexCoord dests[hive::kMaxDestinations];
  const int sn = hive::generatePieceMoves(g, 6, dests);
  CHECK(sn == 2);
  CHECK(containsHex(dests, sn, 2, -1));
  CHECK(containsHex(dests, sn, 1, 1));
  CHECK(!containsHex(dests, sn, 0, -1));  // 1 step only
  CHECK(!containsHex(dests, sn, 1, -1));  // 2 steps only
  CHECK(!containsHex(dests, sn, -1, 0));  // origin

  // Same hive with White Ant at (-1,0): reaches all 7 other perimeter hexes!
  hive::Game gAnt;
  hive::reset(gAnt);
  putPiece(gAnt, hive::kWhiteQueen, 0, 0);
  putPiece(gAnt, hive::kBlackQueen, 1, 0);
  putPiece(gAnt, 8, -1, 0);  // White Ant
  const int an = hive::generatePieceMoves(gAnt, 8, dests);
  CHECK(an == 7);
  CHECK(!containsHex(dests, an, -1, 0));
  CHECK(containsHex(dests, an, 2, 0));
  CHECK(containsHex(dests, an, 2, -1));
  CHECK(containsHex(dests, an, 1, 1));
}

void testStackingColorCoveredQueenAndWinDraw() {
  // White Beetle stacked on Black Queen at (0,0):
  // 1. Hex color becomes WHITE -> White can place next to (0,0), Black cannot!
  // 2. StackInfo reports height 2 and hasCoveredQueen(kBlack) == true!
  // 3. Surrounding (0,0) on all 6 sides wins for WHITE even though White Beetle is on top!
  hive::Game g;
  hive::reset(g);
  putPiece(g, hive::kWhiteQueen, -2, 0);
  putPiece(g, 8, -1, 0);
  putPiece(g, hive::kBlackQueen, 0, 0);
  putPiece(g, 1, 0, 0);  // White Beetle on top of Black Queen!

  hive::StackInfo st;
  hive::stackAt(g, 0, 0, st);
  CHECK(st.height == 2);
  CHECK(st.topPiece() == 1);
  uint8_t qCol = hive::kWhite;
  CHECK(st.hasCoveredQueen(qCol));
  CHECK(qCol == hive::kBlack);

  // Stack 4 high: add White Beetle 2, Black Beetle 1, Black Beetle 2? Wait: test 4 high (0..3).
  hive::Game g4 = g;
  putPiece(g4, 2, 0, 0);
  putPiece(g4, 12, 0, 0);
  hive::stackAt(g4, 0, 0, st);
  CHECK(st.height == 4);
  CHECK(st.topPiece() == 12);
  CHECK(st.hasCoveredQueen(qCol) && qCol == hive::kBlack);

  // Check placement adjacency on `g`: top of (0,0) is WHITE, so (1,0) touches ONLY White -> legal for White!
  hive::HexCoord places[hive::kMaxDestinations];
  const int wp = hive::generatePlacements(g, hive::kWhite, places);
  CHECK(containsHex(places, wp, 1, 0));
  const int bp = hive::generatePlacements(g, hive::kBlack, places);
  CHECK(bp == 0);  // Black has NO visible top piece anywhere on the board!

  // Surround Black Queen at (0,0) (covered by White Beetle) on 5 of 6 sides, then drop 6th!
  putPiece(g, 9, 1, -1);
  putPiece(g, 10, 0, -1);
  putPiece(g, 3, -1, 1);
  putPiece(g, 4, 0, 1);
  CHECK(hive::queenNeighbors(g, hive::kBlack) == 5);
  CHECK(!hive::over(g));
  g.toMove = hive::kWhite;
  g.whiteTurns = 5;
  g.blackTurns = 5;
  CHECK(hive::applyMove(g, hive::Move::place(5, 1, 0)));  // 6th neighbor!
  CHECK(hive::over(g));
  CHECK(g.winner == hive::kWhite);

  // Simultaneous surround = Draw!
  hive::Game sim;
  hive::reset(sim);
  putPiece(sim, hive::kWhiteQueen, 0, 0);
  putPiece(sim, hive::kBlackQueen, 1, 0);
  // Surround (0,0) except (1,-1), and surround (1,0) except (1,-1)!
  // Shared neighbors of (0,0) and (1,0) are (1,-1) and (0,1).
  putPiece(sim, 8, 0, -1);
  putPiece(sim, 9, -1, 0);
  putPiece(sim, 10, -1, 1);
  putPiece(sim, 3, 0, 1);   // shared neighbor 2
  putPiece(sim, 19, 2, -1);
  putPiece(sim, 20, 2, 0);
  putPiece(sim, 21, 1, 1);
  // Put White Ant at (2,-2) ready to move into (1,-1) and complete BOTH surrounds at once!
  putPiece(sim, 4, 2, -2);
  sim.toMove = hive::kWhite;
  sim.whiteTurns = 5;
  sim.blackTurns = 5;
  CHECK(hive::queenNeighbors(sim, hive::kWhite) == 5);
  CHECK(hive::queenNeighbors(sim, hive::kBlack) == 5);
  // Move Grasshopper 4? Wait: put White Ant 8 free or place Ant? Use White Spider/Ant at (-2,1) -> (1,-1):
  // Better: put White Ant at (2,-2) (Wait: id 4 is Grasshopper; use White Beetle 1 at (2,-1) or put White Ant 8?
  // Let's put White Beetle 1 on top of (0,-1) so it slides straight onto (1,-1)!
  putPiece(sim, 1, 0, -1);
  CHECK(hive::applyMove(sim, hive::Move::slide(1, 1, -1)));
  CHECK(hive::over(sim));
  CHECK(sim.winner == hive::kDraw);
}

void testForcedPassAndThreefoldRepetition() {
  // Forced pass: Black has only its Queen on board, covered by a White Beetle,
  // so Black has 0 placement hexes and 0 mobile pieces -> only Move::pass()!
  hive::Game g;
  hive::reset(g);
  putPiece(g, hive::kWhiteQueen, -1, 0);
  putPiece(g, hive::kBlackQueen, 0, 0);
  putPiece(g, 1, 0, 0);  // White Beetle covering Black Queen
  g.toMove = hive::kBlack;
  g.whiteTurns = 2;
  g.blackTurns = 1;

  hive::Move moves[hive::kMaxMoves];
  const int n = hive::generateMoves(g, moves);
  CHECK(n == 1);
  CHECK(moves[0].isPlace == hive::kMovePass);
  CHECK(hive::isLegalMove(g, hive::Move::pass()));
  CHECK(hive::applyMove(g, hive::Move::pass()));
  CHECK(g.toMove == hive::kWhite);

  // White has legal moves, so passing is ILLEGAL for White!
  CHECK(!hive::isLegalMove(g, hive::Move::pass()));
  CHECK(!hive::applyMove(g, hive::Move::pass()));

  // Threefold repetition test: shuttle White Ant and Black Ant back and forth.
  hive::Game rep;
  hive::reset(rep);
  putPiece(rep, hive::kWhiteQueen, 0, 0);
  putPiece(rep, hive::kBlackQueen, 1, 0);
  putPiece(rep, 8, -1, 0);   // White Ant
  putPiece(rep, 19, 2, 0);   // Black Ant
  rep.toMove = hive::kWhite;
  rep.whiteTurns = 2;
  rep.blackTurns = 2;

  // Cycle 1: move out and back (records 1st occurrence after cycle 1? Actually
  // record initial position after 1st shuttle).
  for (int cycle = 0; cycle < 3 && !hive::over(rep); ++cycle) {
    CHECK(hive::applyMove(rep, hive::Move::slide(8, -1, 1)));
    if (hive::over(rep)) break;
    CHECK(hive::applyMove(rep, hive::Move::slide(19, 2, -1)));
    if (hive::over(rep)) break;
    CHECK(hive::applyMove(rep, hive::Move::slide(8, -1, 0)));
    if (hive::over(rep)) break;
    CHECK(hive::applyMove(rep, hive::Move::slide(19, 2, 0)));
  }
  CHECK(hive::over(rep));
  CHECK(rep.winner == hive::kDraw);
}

void testTranslationInvariantHashAndRecentering() {
  hive::Game a;
  hive::reset(a);
  putPiece(a, hive::kWhiteQueen, 0, 0);
  putPiece(a, hive::kBlackQueen, 1, 0);
  putPiece(a, 8, -1, 0);

  hive::Game b = a;
  for (int i = 0; i < hive::kPieceCount; ++i) {
    if (b.pieces[i].level >= 0) {
      b.pieces[i].q = static_cast<int8_t>(b.pieces[i].q + 15);
      b.pieces[i].r = static_cast<int8_t>(b.pieces[i].r - 11);
    }
  }
  CHECK(hive::positionHash(a) == hive::positionHash(b));

  // Trigger recentering by placing pieces near q=49.
  hive::Game c;
  hive::reset(c);
  putPiece(c, hive::kWhiteQueen, 48, 0);
  putPiece(c, hive::kBlackQueen, 49, 0);
  putPiece(c, 8, 47, 0);
  c.toMove = hive::kWhite;
  c.whiteTurns = 2;
  c.blackTurns = 2;
  CHECK(hive::applyMove(c, hive::Move::slide(8, 50, 0)));
  // After recentering, coordinates should be near 0!
  CHECK(c.pieces[hive::kWhiteQueen].q >= -5 && c.pieces[hive::kWhiteQueen].q <= 5);
  CHECK(isHiveConnected(c));
}

void testAiTacticsAndDeterminism() {
  auto ws = std::make_unique<hiveai::Workspace>();

  // 1. Mate-in-1 puzzle: Black Queen has 5 neighbors, White Ant can close 6th!
  hive::Game g;
  hive::reset(g);
  putPiece(g, hive::kBlackQueen, 0, 0);
  putPiece(g, 19, 1, -1);
  putPiece(g, 20, 0, -1);
  putPiece(g, hive::kWhiteQueen, -1, 0);
  putPiece(g, 9, -1, 1);
  putPiece(g, 10, 0, 1);
  putPiece(g, 8, -2, 0);  // free White Ant ready to slide to (1,0)!
  g.toMove = hive::kWhite;
  g.whiteTurns = 4;
  g.blackTurns = 4;

  for (int lvl = 0; lvl < 3; ++lvl) {
    const hiveai::Settings cfg = hiveai::settingsFor(static_cast<hive::Level>(lvl));
    hiveai::Stats st{};
    const hive::Move m = hiveai::chooseMove(g, cfg, 12345u, ws.get(), &st);
    CHECK(hive::isLegalMove(g, m));
    CHECK(st.nodes <= cfg.nodeBudget + 1);
    hive::Game after = g;
    CHECK(hive::applyMove(after, m));
    CHECK(hive::over(after));
    CHECK(after.winner == hive::kWhite);
  }

  // 2. Determinism check.
  const hiveai::Settings med = hiveai::settingsFor(hive::Level::Medium);
  const hive::Move m1 = hiveai::chooseMove(g, med, 999u, ws.get(), nullptr);
  const hive::Move m2 = hiveai::chooseMove(g, med, 999u, ws.get(), nullptr);
  CHECK(m1 == m2);

  // 3. OOM fallback (ws == nullptr) still plays a winning legal move.
  const hive::Move mFallback = hiveai::chooseMove(g, med, 999u, nullptr, nullptr);
  CHECK(hive::isLegalMove(g, mFallback));
  hive::Game afterFb = g;
  CHECK(hive::applyMove(afterFb, mFallback));
  CHECK(afterFb.winner == hive::kWhite);
}

void testAiSelfPlaySoak() {
  auto ws = std::make_unique<hiveai::Workspace>();
  uint32_t rng = 0x20261217u;
  auto nextRng = [&]() -> uint32_t {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
  };

  int totalPlies = 0;
  int winsW = 0, winsB = 0, draws = 0;
  int illegalCount = 0;
  int disconnectedCount = 0;
  int queenRuleViolations = 0;

  // Play 200 full games: 150 fast random/Easy games + 40 Easy/Medium + 10 Medium/Hard!
  for (int gameIdx = 0; gameIdx < 200; ++gameIdx) {
    hive::Game g;
    hive::reset(g);

    const int maxPlies = 160;
    for (int ply = 0; ply < maxPlies && !hive::over(g); ++ply) {
      hive::Move move;
      if (gameIdx < 150) {
        // Mix of Easy AI and random legal moves to explore wide exotic positions.
        if ((ply % 3) == 0) {
          hiveai::Settings fast{1, 120, 40};
          move = hiveai::chooseMove(g, fast, nextRng(), ws.get(), nullptr);
        } else {
          hive::Move all[hive::kMaxMoves];
          const int n = hive::generateMoves(g, all);
          if (n <= 0) {
            ++illegalCount;
            break;
          }
          move = all[nextRng() % static_cast<uint32_t>(n)];
        }
      } else if (gameIdx < 190) {
        hiveai::Settings s = (g.toMove == hive::kWhite) ? hiveai::Settings{1, 200, 35}
                                                        : hiveai::Settings{2, 500, 10};
        move = hiveai::chooseMove(g, s, nextRng(), ws.get(), nullptr);
      } else {
        hiveai::Settings s = (g.toMove == hive::kWhite) ? hiveai::Settings{2, 800, 5}
                                                        : hiveai::Settings{3, 1800, 0};
        move = hiveai::chooseMove(g, s, nextRng(), ws.get(), nullptr);
      }

      if (!hive::isLegalMove(g, move) || !hive::applyMove(g, move)) {
        ++illegalCount;
        break;
      }
      ++totalPlies;

      // Verify fundamental invariants after EVERY SINGLE PLY:
      if (!isHiveConnected(g)) ++disconnectedCount;
      if (g.whiteTurns >= 4 && !hive::queenPlaced(g, hive::kWhite)) {
        // Only allowed if White had 0 legal placements on turn 4 (all covered by opponent).
        hive::HexCoord p[hive::kMaxDestinations];
        if (hive::generatePlacements(g, hive::kWhite, p) > 0 && g.lastWasPlace != hive::kMovePass) {
          ++queenRuleViolations;
        }
      }

      // Periodically cross-check Tarjan articulation points against BFS breaksHive!
      if ((totalPlies % 17) == 0 && !hive::over(g)) {
        hive::HexCoord hexes[hive::kPieceCount];
        int hc = 0;
        uint32_t mask = 0;
        hive::articulationHexes(g, hexes, hc, mask);
        for (int i = 0; i < hc; ++i) {
          if (hive::stackHeight(g, hexes[i].q, hexes[i].r) == 1) {
            const uint8_t top = hive::topPieceAt(g, hexes[i].q, hexes[i].r);
            CHECK(((mask & (1u << i)) != 0) == hive::breaksHive(g, top));
          }
        }
      }
    }

    if (g.winner == hive::kWhite) ++winsW;
    else if (g.winner == hive::kBlack) ++winsB;
    else if (g.winner == hive::kDraw) ++draws;
  }

  CHECK(illegalCount == 0);
  CHECK(disconnectedCount == 0);
  CHECK(queenRuleViolations == 0);
  CHECK(totalPlies > 3000);
  std::printf("  soak: 200 games, %d plies, W=%d B=%d D=%d (cap=%d)\n",
              totalPlies, winsW, winsB, draws, 200 - winsW - winsB - draws);
}

void testSaveRoundTrip() {
  hivesave::Save orig;
  orig.wins = 7;
  orig.losses = 3;
  orig.draws = 2;
  orig.opponent = hive::Opponent::Human;
  orig.level = hive::Level::Hard;
  orig.playAs = hive::kBlack;
  orig.hasHistory = true;
  orig.lastResult = hivesave::kLastDraw;
  orig.lastPieces[0] = hive::PiecePos{0, 0, 0};
  orig.lastPieces[11] = hive::PiecePos{1, -1, 0};
  orig.lastPieces[1] = hive::PiecePos{1, -1, 1};
  orig.inProgress = true;
  orig.seat = hive::kBlack;
  hive::reset(orig.game);
  CHECK(hive::applyMove(orig.game, hive::Move::place(hive::kWhiteQueen, 0, 0)));
  CHECK(hive::applyMove(orig.game, hive::Move::place(hive::kBlackQueen, 1, 0)));
  CHECK(hive::applyMove(orig.game, hive::Move::place(1, -1, 0)));
  CHECK(hive::applyMove(orig.game, hive::Move::place(12, 2, 0)));

  char buf[hivesave::kMaxLineBytes];
  const int len = hivesave::pack(orig, buf, sizeof(buf));
  CHECK(len > 0 && len < hivesave::kMaxLineBytes);

  // Too-small buffer must return 0 rather than truncating.
  char tiny[32];
  CHECK(hivesave::pack(orig, tiny, sizeof(tiny)) == 0);

  hivesave::Save loaded;
  CHECK(hivesave::unpack(buf, loaded));
  CHECK(loaded.wins == orig.wins);
  CHECK(loaded.losses == orig.losses);
  CHECK(loaded.draws == orig.draws);
  CHECK(loaded.opponent == orig.opponent);
  CHECK(loaded.level == orig.level);
  CHECK(loaded.playAs == orig.playAs);
  CHECK(loaded.hasHistory == orig.hasHistory);
  CHECK(loaded.lastResult == orig.lastResult);
  CHECK(loaded.inProgress == orig.inProgress);
  CHECK(loaded.seat == orig.seat);
  CHECK(std::memcmp(&loaded.game, &orig.game, sizeof(hive::Game)) == 0);
  for (int i = 0; i < hive::kPieceCount; ++i) {
    CHECK(loaded.lastPieces[i].q == orig.lastPieces[i].q);
    CHECK(loaded.lastPieces[i].r == orig.lastPieces[i].r);
    CHECK(loaded.lastPieces[i].level == orig.lastPieces[i].level);
  }

  // Wrong version rejected without mutating target.
  hivesave::Save keep = loaded;
  CHECK(!hivesave::unpack("99 0 0 0 0 0 0\n", keep));
  CHECK(keep.wins == 7);

  // Short older save (checkpoint 1 only) accepted cleanly.
  hivesave::Save older;
  CHECK(hivesave::unpack("1 4 2 1 0 2 1\n", older));
  CHECK(older.wins == 4 && older.losses == 2 && older.draws == 1);
  CHECK(older.level == hive::Level::Hard && older.playAs == hive::kBlack);
  CHECK(!older.hasHistory && !older.inProgress);

  // recordAfterLink keeps whichever has more completed games.
  hivesave::Record mem{5, 2, 1, true, hivesave::kLastWin};
  hivesave::Record card{4, 2, 1, true, hivesave::kLastLoss};
  const hivesave::Record kept = hivesave::recordAfterLink(mem, card);
  CHECK(kept.wins == 5 && kept.lastResult == hivesave::kLastWin);
}

}  // namespace

int main() {
  testPieceInventoryAndWireInvariants();
  testOpeningPlacementsAndQueenByTurn4();
  testOneHiveArticulationPoints();
  testGateRuleGroundAndElevated();
  testGroundSlideContinuityNoGapJumping();
  testSpiderAndAntMovement();
  testStackingColorCoveredQueenAndWinDraw();
  testForcedPassAndThreefoldRepetition();
  testTranslationInvariantHashAndRecentering();
  testAiTacticsAndDeterminism();
  testAiSelfPlaySoak();
  testSaveRoundTrip();

  std::printf("test_hive: %d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}
