// Host tests for Azul rules, scoring, AI, and save serialization.
// Freestanding C++17: no Arduino, no renderer, no device.

#include <cstdio>
#include <cstring>

#include "../../src/apps_local/azul/AzulAi.h"
#include "../../src/apps_local/azul/AzulCore.h"
#include "../../src/apps_local/azul/AzulSave.h"

namespace {

int checksRun = 0;
int checksFailed = 0;

void check(const bool condition, const char* what, const int line) {
  checksRun++;
  if (condition) return;
  checksFailed++;
  std::printf("FAIL test_azul.cpp:%d  %s\n", line, what);
}

#define CHECK(expr) check((expr), #expr, __LINE__)

using namespace azul;

void testWallLayout() {
  for (int r = 0; r < kWallSize; ++r) {
    uint8_t seenMotif = 0;
    for (int c = 0; c < kWallSize; ++c) {
      const uint8_t m = wallMotif(r, c);
      CHECK(m < kMotifCount);
      CHECK(wallCol(r, m) == c);
      seenMotif = static_cast<uint8_t>(seenMotif | static_cast<uint8_t>(1u << m));
    }
    CHECK(seenMotif == 0x1Fu);
  }
  for (int c = 0; c < kWallSize; ++c) {
    uint8_t seenMotif = 0;
    for (int r = 0; r < kWallSize; ++r) {
      seenMotif = static_cast<uint8_t>(seenMotif | static_cast<uint8_t>(1u << wallMotif(r, c)));
    }
    CHECK(seenMotif == 0x1Fu);
  }
}

void testInitialDeal() {
  Game g;
  newGame(g, 12345u, 0);
  CHECK(g.currentPhase() == Phase::Drafting);
  CHECK(g.round == 1);
  CHECK(g.turn == 0);
  CHECK(g.centerHasFirstPlayer == 1);
  CHECK(centerTileCount(g) == 0);
  CHECK(bagTileCount(g) == kTotalTiles - kFactoryCount * kFactorySize);
  CHECK(lidTileCount(g) == 0);
  for (int f = 0; f < kFactoryCount; ++f) {
    CHECK(factoryTileCount(g, f) == kFactorySize);
  }
  CHECK(tilesConserved(g));
}

void testFactoryAndCenterDrafting() {
  Game g;
  newGame(g, 42u, 0);
  // Set up Factory 0 deterministically: [0, 0, 1, 2].
  for (int m = 0; m < kMotifCount; ++m) g.bag[m] = 16;
  for (int f = 0; f < kFactoryCount; ++f) {
    for (int s = 0; s < kFactorySize; ++s) g.factories[f][s] = static_cast<uint8_t>(s % 4);
  }
  // Put two 0s, one 1, one 2 in factory 0 (adjust bag to conserve tiles).
  // Easier: set exact board with conservation via newGame and read actual factory 0.
  newGame(g, 777u, 0);
  const uint8_t pickedMotif = g.factories[0][0];
  const int expectedTaken = sourceCount(g, 0, pickedMotif);
  const int expectedToCenter = kFactorySize - expectedTaken;

  CHECK(expectedTaken >= 1);
  CHECK(applyMove(g, Move{0, pickedMotif, 2}));  // Place on row 2 (cap 3)
  CHECK(factoryTileCount(g, 0) == 0);
  CHECK(centerTileCount(g) == expectedToCenter);
  CHECK(g.centerHasFirstPlayer == 1);  // Still in center after factory draft
  CHECK(g.turn == 1);
  CHECK(tilesConserved(g));

  // Reject drafting again from empty factory 0.
  CHECK(!isLegalMove(g, Move{0, pickedMotif, 0}));

  // If center has tiles, player 1 drafts from center and receives First-Player token.
  if (centerTileCount(g) > 0) {
    uint8_t cm = 0;
    for (uint8_t m = 0; m < kMotifCount; ++m) {
      if (g.center[m] > 0) {
        cm = m;
        break;
      }
    }
    const int centerN = g.center[cm];
    CHECK(applyMove(g, Move{kSourceCenter, cm, 4}));
    CHECK(g.center[cm] == 0);
    CHECK(g.centerHasFirstPlayer == 0);
    CHECK(g.nextFirstPlayer == 1);
    CHECK(g.players[1].floorCount >= 1);
    CHECK(g.players[1].floorTiles[0] == kFirstPlayerToken);
    CHECK(g.players[1].lineCount[4] == static_cast<uint8_t>(centerN));
    CHECK(g.turn == 0);
    CHECK(tilesConserved(g));
  }
}

void testPatternLineLegalityAndFloorOverflow() {
  Game g;
  newGame(g, 1u, 0);
  // Build a controlled conserved position.
  g = Game{};
  g.rng = 1u;
  g.phase = static_cast<uint8_t>(Phase::Drafting);
  g.winner = kWinnerNone;
  g.round = 1;
  g.centerHasFirstPlayer = 1;
  for (int p = 0; p < kPlayerCount; ++p) {
    for (int r = 0; r < kPatternLines; ++r) g.players[p].lineMotif[r] = kNoMotif;
    for (int i = 0; i < kFloorCap; ++i) g.players[p].floorTiles[i] = kNoMotif;
  }
  for (int f = 0; f < kFactoryCount; ++f) {
    for (int s = 0; s < kFactorySize; ++s) g.factories[f][s] = kNoMotif;
  }
  for (int m = 0; m < kMotifCount; ++m) g.bag[m] = kTilesPerMotif;

  // Put 4 of motif 0 in factory 0, and 9 of motif 1 in center (adjust bag).
  g.factories[0][0] = 0;
  g.factories[0][1] = 0;
  g.factories[0][2] = 0;
  g.factories[0][3] = 0;
  g.bag[0] -= 4;
  g.center[1] = 9;
  g.bag[1] -= 9;
  // Already have motif 0 on wall row 1 -> row 1 must reject motif 0.
  g.players[0].wallMask[1] = static_cast<uint8_t>(1u << wallCol(1, 0));
  g.bag[0] -= 1;
  // Row 2 already holds motif 2 (1 tile) -> must reject motif 0.
  g.players[0].lineMotif[2] = 2;
  g.players[0].lineCount[2] = 1;
  g.bag[2] -= 1;
  // Row 3 already full with motif 0 (4 tiles) -> must reject motif 0.
  g.players[0].lineMotif[3] = 0;
  g.players[0].lineCount[3] = 4;
  g.bag[0] -= 4;
  CHECK(tilesConserved(g));

  CHECK(canPlaceOnLine(g.players[0], 0, 0));   // row 0 empty -> legal
  CHECK(!canPlaceOnLine(g.players[0], 0, 1));  // wall row 1 already has motif 0
  CHECK(!canPlaceOnLine(g.players[0], 0, 2));  // row 2 has motif 2
  CHECK(!canPlaceOnLine(g.players[0], 0, 3));  // row 3 already full
  CHECK(canPlaceOnLine(g.players[0], 0, 4));   // row 4 empty -> legal
  CHECK(isLegalMove(g, Move{0, 0, kDestFloor}));

  // Place 4 of motif 0 onto row 0 (cap 1): 1 placed, 3 overflow to floor.
  CHECK(applyMove(g, Move{0, 0, 0}));
  CHECK(g.players[0].lineCount[0] == 1);
  CHECK(g.players[0].lineMotif[0] == 0);
  CHECK(g.players[0].floorCount == 3);
  CHECK(tilesConserved(g));

  // Player 1 drafts 9 of motif 1 from center directly to floor:
  // First-player token + 6 tiles fill the 7 floor slots, remaining 3 spill to lid!
  // This also empties the offer and triggers round scoring!
  CHECK(applyMove(g, Move{kSourceCenter, 1, kDestFloor}));
  CHECK(g.currentPhase() == Phase::RoundOver);
  // Player 1 had 7 floor slots (-14 penalty), score floors at 0.
  CHECK(g.players[1].score == 0);
  CHECK(g.players[1].lastRoundFloorPen == 14);
  CHECK(g.players[1].floorCount == 0);
  // All 9 motif-1 tiles went to lid (3 overflow + 6 cleared from floor).
  CHECK(g.lid[1] == 9);
  CHECK(g.nextFirstPlayer == 1);
  CHECK(tilesConserved(g));
}

void testExactAdjacencyScoring() {
  uint8_t wall[kWallSize] = {};

  // 1. Isolated tile at (2, 2): +1.
  wall[2] |= (1u << 2);
  CHECK(wallPlacementScore(wall, 2, 2) == 1);

  // 2. Horizontal neighbor at (2, 3): horizontal run of 2 -> +2.
  wall[2] |= (1u << 3);
  CHECK(wallPlacementScore(wall, 2, 3) == 2);

  // 3. Horizontal extend at (2, 1): horizontal run of 3 -> +3.
  wall[2] |= (1u << 1);
  CHECK(wallPlacementScore(wall, 2, 1) == 3);

  // 4. Vertical neighbor at (1, 2): vertical run of 2 -> +2.
  wall[1] |= (1u << 2);
  CHECK(wallPlacementScore(wall, 1, 2) == 2);

  // 5. Cross placement at (1, 1) with (1, 2) to right and (2, 1) below:
  //    Horizontal run = 2 ({1,1},{1,2}), Vertical run = 2 ({1,1},{2,1}) -> 2 + 2 = 4!
  wall[1] |= (1u << 1);
  CHECK(wallPlacementScore(wall, 1, 1) == 4);

  // 6. Larger cross at (1, 3) with (1,1)(1,2)(1,3) horizontal=3 and (1,3)(2,3) vertical=2 -> 3 + 2 = 5!
  wall[1] |= (1u << 3);
  CHECK(wallPlacementScore(wall, 1, 3) == 5);
}

void testTopToBottomChainingAndScoreFloorZero() {
  Game g;
  g = Game{};
  g.rng = 9u;
  g.phase = static_cast<uint8_t>(Phase::Drafting);
  g.winner = kWinnerNone;
  g.round = 1;
  g.centerHasFirstPlayer = 0;
  g.nextFirstPlayer = 0;
  for (int p = 0; p < kPlayerCount; ++p) {
    for (int r = 0; r < kPatternLines; ++r) g.players[p].lineMotif[r] = kNoMotif;
    for (int i = 0; i < kFloorCap; ++i) g.players[p].floorTiles[i] = kNoMotif;
  }
  for (int f = 0; f < kFactoryCount; ++f) {
    for (int s = 0; s < kFactorySize; ++s) g.factories[f][s] = kNoMotif;
  }
  for (int m = 0; m < kMotifCount; ++m) g.bag[m] = kTilesPerMotif;

  // Setup player 0 to complete row 0 (motif 1 -> col 1) and row 1 (motif 0 -> col 1) in SAME round!
  // Top-to-bottom: row 0 places at (0,1) = +1; row 1 places at (1,1) adjacent to (0,1) = +2 -> total +3!
  g.players[0].lineMotif[0] = 1;
  g.players[0].lineCount[0] = 1;
  g.bag[1] -= 1;

  g.players[0].lineMotif[1] = 0;
  g.players[0].lineCount[1] = 1;
  g.bag[0] -= 1;

  // Put 1 tile of motif 0 in center so player 0 finishes row 1 and ends the round.
  g.center[0] = 1;
  g.bag[0] -= 1;

  // Give player 1 three floor tiles (-4 penalty) with starting score 2 -> must floor at 0!
  g.players[1].score = 2;
  g.players[1].floorTiles[0] = 2;
  g.players[1].floorTiles[1] = 2;
  g.players[1].floorTiles[2] = 2;
  g.players[1].floorCount = 3;
  g.bag[2] -= 3;
  CHECK(tilesConserved(g));

  CHECK(applyMove(g, Move{kSourceCenter, 0, 1}));
  CHECK(g.currentPhase() == Phase::RoundOver);
  CHECK(g.players[0].lastRoundWallPts == 3);
  CHECK(g.players[0].score == 3);
  CHECK(g.players[0].lastRoundPlacedMask == 0b00011u);
  CHECK(g.players[1].lastRoundFloorPen == 4);
  CHECK(g.players[1].score == 0);
  CHECK(tilesConserved(g));
}

void testBagRefillFromLid() {
  Game g;
  g = Game{};
  g.rng = 333u;
  g.phase = static_cast<uint8_t>(Phase::RoundOver);
  g.winner = kWinnerNone;
  g.round = 4;
  g.nextFirstPlayer = 1;
  for (int p = 0; p < kPlayerCount; ++p) {
    for (int r = 0; r < kPatternLines; ++r) g.players[p].lineMotif[r] = kNoMotif;
    for (int i = 0; i < kFloorCap; ++i) g.players[p].floorTiles[i] = kNoMotif;
  }
  for (int f = 0; f < kFactoryCount; ++f) {
    for (int s = 0; s < kFactorySize; ++s) g.factories[f][s] = kNoMotif;
  }
  // Only 6 tiles left in bag, 94 in lid -> dealNextRound needs 20 tiles and MUST refill from lid!
  g.bag[0] = 2;
  g.bag[1] = 4;
  g.lid[0] = 18;
  g.lid[1] = 16;
  g.lid[2] = 20;
  g.lid[3] = 20;
  g.lid[4] = 20;
  CHECK(tilesConserved(g));

  CHECK(dealNextRound(g));
  CHECK(g.currentPhase() == Phase::Drafting);
  CHECK(g.round == 5);
  CHECK(g.turn == 1);
  CHECK(g.centerHasFirstPlayer == 1);
  CHECK(lidTileCount(g) == 0);
  CHECK(bagTileCount(g) == 80);
  for (int f = 0; f < kFactoryCount; ++f) CHECK(factoryTileCount(g, f) == 4);
  CHECK(tilesConserved(g));
}

void testEndGameBonusesAndTiebreaker() {
  // Verify exact row (+2), column (+7), motif (+10) bonuses.
  uint8_t wall[kWallSize] = {
      0b11111,  // full row 0 (+2)
      0b00101,  // col 0 and col 2 set
      0b01101,  // col 0, col 2, col 3 set
      0b10101,  // col 0, col 2, col 4 set
      0b00111,  // col 0, col 1, col 2 set
  };
  // Check complete rows: row 0 -> 1 row (+2).
  // Check complete cols: col 0 (all 5 set) and col 2 (all 5 set) -> 2 cols (+14).
  // Check complete motifs:
  //   motif 0 is at (0,0),(1,1),(2,2),(3,3),(4,4) -> (1,1) missing
  //   motif 1 is at (0,1),(1,2),(2,3),(3,4),(4,0) -> ALL 5 SET! (+10)
  const EndBonuses b = computeEndBonuses(wall);
  CHECK(b.rows == 1);
  CHECK(b.cols == 2);
  CHECK(b.motifs == 1);
  CHECK(b.total() == 2 + 14 + 10);

  // Trigger GameOver with tied final scores: player with MORE complete rows wins!
  Game g;
  g = Game{};
  g.rng = 7u;
  g.phase = static_cast<uint8_t>(Phase::Drafting);
  g.winner = kWinnerNone;
  g.round = 5;
  g.centerHasFirstPlayer = 0;
  for (int p = 0; p < kPlayerCount; ++p) {
    for (int r = 0; r < kPatternLines; ++r) g.players[p].lineMotif[r] = kNoMotif;
    for (int i = 0; i < kFloorCap; ++i) g.players[p].floorTiles[i] = kNoMotif;
  }
  for (int f = 0; f < kFactoryCount; ++f) {
    for (int s = 0; s < kFactorySize; ++s) g.factories[f][s] = kNoMotif;
  }
  for (int m = 0; m < kMotifCount; ++m) g.bag[m] = kTilesPerMotif;

  // Player 0: 4 tiles on row 0 (cols 1..4), completes col 0 (motif 0) with last move -> 1 full row (+2), wall +5.
  g.players[0].wallMask[0] = 0b11110;
  g.players[0].score = 10;  // 10 + 5 (wall) + 2 (1 row) = 17
  // Player 1: already has 2 full rows (rows 0 and 1, 10 tiles) -> +4 bonus; base score 13 -> 13 + 4 = 17!
  // Wait: player 0 has 1 complete row, player 1 has 2 complete rows -> same score 17, player 1 MUST win tiebreak!
  g.players[1].wallMask[0] = 0b11111;
  g.players[1].wallMask[1] = 0b11111;
  g.players[1].score = 13;

  // Adjust bag for wall tiles + 1 center tile of motif 0.
  for (int p = 0; p < kPlayerCount; ++p) {
    for (int r = 0; r < kWallSize; ++r) {
      for (int c = 0; c < kWallSize; ++c) {
        if (g.players[p].wallHas(r, c)) g.bag[wallMotif(r, c)]--;
      }
    }
  }
  g.center[0] = 1;
  g.bag[0]--;
  CHECK(tilesConserved(g));

  CHECK(applyMove(g, Move{kSourceCenter, 0, 0}));
  CHECK(g.currentPhase() == Phase::GameOver);
  CHECK(g.players[0].score == 17);
  CHECK(g.players[1].score == 17);
  CHECK(g.winner == 1);  // Tiebreaker: 2 complete rows vs 1
}

void testAiFullGameSoak() {
  int hardWins = 0;
  int easyWins = 0;
  const int kMatches = 20;

  for (int i = 0; i < kMatches; ++i) {
    Game g;
    const uint32_t seed = 1000u + static_cast<uint32_t>(i * 97);
    newGame(g, seed, static_cast<uint8_t>(i & 1));
    uint32_t aiRng = seed ^ 0xCAFEBABEu;
    int turns = 0;

    while (g.currentPhase() != Phase::GameOver && turns < 500) {
      if (g.currentPhase() == Phase::RoundOver) {
        CHECK(dealNextRound(g));
        CHECK(tilesConserved(g));
        continue;
      }
      const Difficulty diff = g.turn == 0 ? Difficulty::Hard : Difficulty::Easy;
      Move mv{};
      CHECK(chooseAiMove(g, diff, aiRng, mv));
      CHECK(isLegalMove(g, mv));
      CHECK(applyMove(g, mv));
      CHECK(tilesConserved(g));
      turns++;
    }
    CHECK(g.currentPhase() == Phase::GameOver);
    CHECK(g.winner == 0 || g.winner == 1 || g.winner == kWinnerDraw);
    CHECK(hasCompleteRow(g.players[0].wallMask) || hasCompleteRow(g.players[1].wallMask));
    if (g.winner == 0) hardWins++;
    if (g.winner == 1) easyWins++;
  }

  // Hard AI should decisively beat Easy AI over 20 games.
  CHECK(hardWins > easyWins);

  // Also soak Medium vs Medium to exercise every difficulty.
  for (int i = 0; i < 6; ++i) {
    Game g;
    newGame(g, 5000u + static_cast<uint32_t>(i * 31), 0);
    uint32_t aiRng = 77u + static_cast<uint32_t>(i);
    int steps = 0;
    while (g.currentPhase() != Phase::GameOver && steps < 500) {
      if (g.currentPhase() == Phase::RoundOver) {
        CHECK(dealNextRound(g));
        continue;
      }
      Move mv{};
      CHECK(chooseAiMove(g, Difficulty::Medium, aiRng, mv));
      CHECK(applyMove(g, mv));
      CHECK(tilesConserved(g));
      steps++;
    }
    CHECK(g.currentPhase() == Phase::GameOver);
  }
}

void testSaveRoundTrip() {
  azulsave::Save s;
  s.wins = 12;
  s.losses = 5;
  s.draws = 1;
  s.highScore = 88;
  s.difficulty = Difficulty::Hard;
  s.hasHistory = true;
  s.lastWon = true;
  s.lastScore = 88;
  s.lastOppScore = 64;
  s.lastWallMask[0] = 0b11111;
  s.lastWallMask[1] = 0b01011;
  s.lastWallMask[2] = 0b10100;
  s.lastWallMask[3] = 0b00110;
  s.lastWallMask[4] = 0b00001;
  s.inProgress = true;
  s.seat = 0;
  newGame(s.game, 4242u, 0);
  uint32_t rng = 99u;
  for (int k = 0; k < 5; ++k) {
    Move mv{};
    CHECK(chooseAiMove(s.game, Difficulty::Medium, rng, mv));
    CHECK(applyMove(s.game, mv));
  }

  char buf[azulsave::kMaxLineBytes];
  const int len = azulsave::pack(s, buf, sizeof(buf));
  CHECK(len > 0 && len < azulsave::kMaxLineBytes);

  azulsave::Save loaded;
  CHECK(azulsave::unpack(buf, loaded));
  CHECK(loaded.wins == s.wins);
  CHECK(loaded.losses == s.losses);
  CHECK(loaded.draws == s.draws);
  CHECK(loaded.highScore == s.highScore);
  CHECK(loaded.difficulty == s.difficulty);
  CHECK(loaded.hasHistory == s.hasHistory);
  CHECK(loaded.lastWon == s.lastWon);
  CHECK(loaded.lastScore == s.lastScore);
  CHECK(loaded.lastOppScore == s.lastOppScore);
  CHECK(std::memcmp(loaded.lastWallMask, s.lastWallMask, sizeof(s.lastWallMask)) == 0);
  CHECK(loaded.inProgress == true);
  CHECK(loaded.seat == s.seat);
  CHECK(std::memcmp(&loaded.game, &s.game, sizeof(Game)) == 0);

  // Reject wrong version and leave target untouched.
  azulsave::Save untouched = loaded;
  CHECK(!azulsave::unpack("99 1 2 3 4 1\n", untouched));
  CHECK(untouched.wins == loaded.wins);

  // Accept short record-only save (forward compatibility).
  azulsave::Save shortSave;
  CHECK(azulsave::unpack("1 3 2 0 55 2\n", shortSave));
  CHECK(shortSave.wins == 3);
  CHECK(shortSave.losses == 2);
  CHECK(shortSave.highScore == 55);
  CHECK(shortSave.difficulty == Difficulty::Hard);
  CHECK(!shortSave.inProgress);

  // Reject tiny pack buffer cleanly.
  char tiny[12];
  CHECK(azulsave::pack(s, tiny, sizeof(tiny)) == 0);

  // recordAfterLink keeps higher game count.
  azulsave::Record counted;
  counted.wins = 4;
  counted.losses = 2;
  counted.highScore = 75;
  azulsave::Record onCard;
  onCard.wins = 3;
  onCard.losses = 2;
  onCard.highScore = 60;
  const azulsave::Record kept = azulsave::recordAfterLink(counted, onCard);
  CHECK(kept.wins == 4 && kept.highScore == 75);
}

}  // namespace

int main() {
  testWallLayout();
  testInitialDeal();
  testFactoryAndCenterDrafting();
  testPatternLineLegalityAndFloorOverflow();
  testExactAdjacencyScoring();
  testTopToBottomChainingAndScoreFloorZero();
  testBagRefillFromLid();
  testEndGameBonusesAndTiebreaker();
  testAiFullGameSoak();
  testSaveRoundTrip();

  std::printf("%d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}
