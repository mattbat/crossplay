#pragma once

// Complete 2-player Azul rules, state, scoring, and link-turn helper.
//
// Freestanding C++17: no Arduino, no renderer, no storage, no heap.
// azul::Game is trivially copyable, zero-padded, and <= 192 bytes so it
// travels verbatim over linkplay::Play<azul::Game>.

#include <cstdint>
#include <type_traits>

namespace azul {

constexpr int kPlayerCount = 2;
constexpr int kMotifCount = 5;
constexpr int kTilesPerMotif = 20;
constexpr int kTotalTiles = kMotifCount * kTilesPerMotif;
constexpr int kFactoryCount = 5;
constexpr int kFactorySize = 4;
constexpr int kWallSize = 5;
constexpr int kPatternLines = 5;
constexpr int kFloorCap = 7;

constexpr uint8_t kNoMotif = 5;
constexpr uint8_t kFirstPlayerToken = 6;

constexpr uint8_t kSourceCenter = 5;
constexpr uint8_t kDestFloor = 5;

constexpr uint8_t kWinnerNone = 255;
constexpr uint8_t kWinnerDraw = 2;

constexpr uint8_t kFloorPenalties[kFloorCap] = {1, 1, 2, 2, 2, 3, 3};

constexpr int kBonusFullRow = 2;
constexpr int kBonusFullCol = 7;
constexpr int kBonusFullMotif = 10;

constexpr int kMaxLegalMoves = 150;

enum class Phase : uint8_t {
  Drafting = 0,
  RoundOver = 1,
  GameOver = 2,
};

enum class Difficulty : uint8_t {
  Easy = 0,
  Medium = 1,
  Hard = 2,
};

inline Difficulty nextDifficulty(const Difficulty d) {
  switch (d) {
    case Difficulty::Easy:
      return Difficulty::Medium;
    case Difficulty::Medium:
      return Difficulty::Hard;
    case Difficulty::Hard:
      return Difficulty::Easy;
  }
  return Difficulty::Medium;
}

inline const char* difficultyLabel(const Difficulty d) {
  switch (d) {
    case Difficulty::Easy:
      return "EASY";
    case Difficulty::Medium:
      return "MEDIUM";
    case Difficulty::Hard:
      return "HARD";
  }
  return "MEDIUM";
}

inline const char* motifName(const uint8_t motif) {
  static constexpr const char* kNames[kMotifCount] = {"STAR", "DIAMOND", "STRIPE", "CROSS", "CHECKER"};
  return motif < kMotifCount ? kNames[motif] : "";
}

// Standard Azul cyclic wall layout:
//   row 0: 0 1 2 3 4
//   row 1: 4 0 1 2 3
//   row 2: 3 4 0 1 2
//   row 3: 2 3 4 0 1
//   row 4: 1 2 3 4 0
constexpr uint8_t wallMotif(const int row, const int col) {
  return static_cast<uint8_t>((col - row + kMotifCount) % kMotifCount);
}

constexpr int wallCol(const int row, const int motif) { return (row + motif) % kWallSize; }

struct Move {
  uint8_t src = 0;    // 0..4 factory, kSourceCenter (5) center
  uint8_t motif = 0;  // 0..4 motif
  uint8_t dest = 0;   // 0..4 pattern line, kDestFloor (5) floor

  bool operator==(const Move& o) const { return src == o.src && motif == o.motif && dest == o.dest; }
  bool operator!=(const Move& o) const { return !(*this == o); }
};

struct EndBonuses {
  int rows = 0;
  int cols = 0;
  int motifs = 0;
  int total() const { return rows * kBonusFullRow + cols * kBonusFullCol + motifs * kBonusFullMotif; }
};

// 28 bytes, alignment 2, zero implicit padding.
struct PlayerBoard {
  uint16_t score = 0;
  uint8_t wallMask[kWallSize] = {};
  uint8_t lineMotif[kPatternLines] = {};
  uint8_t lineCount[kPatternLines] = {};
  uint8_t floorTiles[kFloorCap] = {};
  uint8_t floorCount = 0;
  uint8_t lastRoundWallPts = 0;
  uint8_t lastRoundFloorPen = 0;
  uint8_t lastRoundPlacedMask = 0;

  bool wallHas(const int row, const int col) const {
    if (row < 0 || row >= kWallSize || col < 0 || col >= kWallSize) return false;
    return (wallMask[row] & static_cast<uint8_t>(1u << col)) != 0;
  }

  bool wallHasMotif(const int row, const int motif) const {
    if (row < 0 || row >= kWallSize || motif < 0 || motif >= kMotifCount) return false;
    return wallHas(row, wallCol(row, motif));
  }
};

// 108 bytes, alignment 4, zero implicit padding. Travels directly over LinkPlay.
struct Game {
  uint32_t rng = 1;
  PlayerBoard players[kPlayerCount] = {};
  uint8_t factories[kFactoryCount][kFactorySize] = {};
  uint8_t center[kMotifCount] = {};
  uint8_t bag[kMotifCount] = {};
  uint8_t lid[kMotifCount] = {};
  uint8_t centerHasFirstPlayer = 1;
  uint8_t nextFirstPlayer = 0;
  uint8_t turn = 0;
  uint8_t round = 1;
  uint8_t phase = 0;
  uint8_t winner = kWinnerNone;
  uint8_t hasLastMove = 0;
  uint8_t lastMover = 0;
  uint8_t lastSrc = 0;
  uint8_t lastMotif = 0;
  uint8_t lastDest = 0;
  uint8_t lastCount = 0;
  uint8_t reserved = 0;

  Phase currentPhase() const { return static_cast<Phase>(phase); }
};

static_assert(std::is_trivially_copyable_v<PlayerBoard>, "PlayerBoard must be trivially copyable");
static_assert(std::has_unique_object_representations_v<PlayerBoard>, "PlayerBoard must have no padding");
static_assert(sizeof(PlayerBoard) == 28, "PlayerBoard expected 28 bytes");

static_assert(std::is_trivially_copyable_v<Game>, "azul::Game must be trivially copyable");
static_assert(std::has_unique_object_representations_v<Game>, "azul::Game must have no padding");
static_assert(sizeof(Game) == 108, "azul::Game expected 108 bytes");
static_assert(sizeof(Game) <= 192, "azul::Game must fit one LinkPlay packet (192 bytes)");

// Deterministic PRNG step (full 2^32 LCG period).
uint32_t nextRng(uint32_t& state);

// Starts a fresh 2-player match with 100 tiles in the bag and deals Round 1.
void newGame(Game& game, uint32_t seed, uint8_t firstPlayer = 0);

// Counts tiles of `motif` available in `src` (0..4 factory, kSourceCenter center).
int sourceCount(const Game& game, uint8_t src, uint8_t motif);

// Total remaining tiles in a factory (0..4) or center pool.
int factoryTileCount(const Game& game, int factory);
int centerTileCount(const Game& game);
int bagTileCount(const Game& game);
int lidTileCount(const Game& game);
bool offerEmpty(const Game& game);

// True if `player` can legally place `motif` onto pattern line `row` (0..4).
bool canPlaceOnLine(const PlayerBoard& board, uint8_t motif, int row);

// True if `move` is legal in the current state.
bool isLegalMove(const Game& game, Move move);

// Populates `out` with all legal moves for the current player; returns count.
int listLegalMoves(const Game& game, Move* out, int maxOut);

// Immediate adjacency score for placing a tile at (row, col) given a wallMask
// that ALREADY has (row, col) set.
int wallPlacementScore(const uint8_t wallMask[kWallSize], int row, int col);

// Penalty total for `floorCount` tiles on the Floor Line (0..14).
int floorPenaltyForCount(int floorCount);

// End-game bonus breakdown computed purely from a player's 5x5 wall.
EndBonuses computeEndBonuses(const uint8_t wallMask[kWallSize]);
bool hasCompleteRow(const uint8_t wallMask[kWallSize]);

// Applies a legal drafting move. If the offer becomes empty, automatically
// resolves Wall-Tiling, Floor penalties, and checks Game-End & Bonuses,
// leaving the game in Phase::RoundOver or Phase::GameOver.
bool applyMove(Game& game, Move move);

// Transitions from Phase::RoundOver to the next round's Phase::Drafting.
bool dealNextRound(Game& game);

// Tile conservation check: verifies each of the 5 motifs sums to exactly 20
// across bag, lid, factories, center, pattern lines, walls, and floors.
bool tilesConserved(const Game& game);

// Who may act over LinkPlay. Same pattern as JaipurLink.h: LinkPlay alternates
// strictly, while Azul's nextFirstPlayer decides who opens each round.
enum class LinkAction : uint8_t {
  Wait,  // not your transport turn, or match over
  Move,  // both turns agree in Drafting: play and send
  Pass,  // transport turn is yours, game turn is theirs: resend unchanged
  Deal,  // round is over and you hold transport turn: deal next round and send
};

inline LinkAction linkAction(const Game& game, const int seat, const bool yourTransportTurn) {
  if (!yourTransportTurn) return LinkAction::Wait;
  switch (game.currentPhase()) {
    case Phase::GameOver:
      return LinkAction::Wait;
    case Phase::RoundOver:
      return LinkAction::Deal;
    case Phase::Drafting:
      return game.turn == static_cast<uint8_t>(seat) ? LinkAction::Move : LinkAction::Pass;
  }
  return LinkAction::Wait;
}

}  // namespace azul
