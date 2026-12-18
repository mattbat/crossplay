#pragma once

// Hive (Base 5 Bugs) rules engine. Freestanding C++17: no Arduino, no renderer,
// no heap. The Game struct is trivially copyable, has unique object
// representations (no padding bytes), and fits well inside linkplay's 192-byte
// wire packet so Play Nearby sends the whole board on every move.

#include <cstdint>
#include <type_traits>

namespace hive {

constexpr uint8_t kWhite = 0;
constexpr uint8_t kBlack = 1;
constexpr uint8_t kDraw = 2;
constexpr uint8_t kOngoing = 255;

constexpr uint8_t kPiecesPerPlayer = 11;
constexpr uint8_t kPieceCount = 22;
constexpr uint8_t kWhiteQueen = 0;
constexpr uint8_t kBlackQueen = 11;
constexpr uint8_t kNoPiece = 255;

constexpr int8_t kInReserve = -1;
constexpr int kMaxStack = 5;  // 1 ground piece + up to 4 beetles (2 White, 2 Black)
constexpr int kMaxMoves = 384;
constexpr int kMaxDestinations = 128;
constexpr int kRepetitionHistory = 24;

// Move::isPlace discriminants.
constexpr uint8_t kMoveSlide = 0;
constexpr uint8_t kMovePlace = 1;
constexpr uint8_t kMovePass = 2;

enum class Bug : uint8_t {
  Queen = 0,
  Beetle = 1,
  Grasshopper = 2,
  Spider = 3,
  Ant = 4,
  Count = 5,
};

// Navigation screens and settings shared by screens, save, and activity.
enum class Screen : uint8_t {
  Menu,
  Settings,
  Board,
  Result,
  HowTo,
};

enum class Opponent : uint8_t {
  Computer = 0,
  Human = 1,
};

enum class Level : uint8_t {
  Easy = 0,
  Medium = 1,
  Hard = 2,
  Count_ = 3,
};

// Six cyclic axial directions around a hex. For any direction d, the two shared
// flanking neighbors between H and H + dir[d] are H + dir[(d + 1) % 6] and
// H + dir[(d + 5) % 6].
constexpr int8_t kDirQ[6] = {1, 1, 0, -1, -1, 0};
constexpr int8_t kDirR[6] = {0, -1, -1, 0, 1, 1};

struct HexCoord {
  int8_t q = 0;
  int8_t r = 0;

  constexpr bool operator==(const HexCoord& o) const { return q == o.q && r == o.r; }
  constexpr bool operator!=(const HexCoord& o) const { return !(*this == o); }
};

struct PiecePos {
  int8_t q;      // axial q (0 while in reserve)
  int8_t r;      // axial r (0 while in reserve)
  int8_t level;  // -1 = in reserve, 0 = ground, 1..4 = stacked on top
};
static_assert(sizeof(PiecePos) == 3, "PiecePos must stay 3 bytes with no padding");

struct Game {
  PiecePos pieces[kPieceCount];          // 66 bytes (0..65)
  uint8_t toMove;                        // 0 = White, 1 = Black (66)
  uint8_t winner;                        // kWhite, kBlack, kDraw, or kOngoing (67)
  uint8_t whiteTurns;                    // turns taken by White (68)
  uint8_t blackTurns;                    // turns taken by Black (69)
  uint16_t ply;                          // total plies played (70..71)
  int8_t lastFromQ;                      // origin q of last board move (72)
  int8_t lastFromR;                      // origin r of last board move (73)
  int8_t lastToQ;                        // destination q of last move (74)
  int8_t lastToR;                        // destination r of last move (75)
  uint8_t lastPiece;                     // piece id 0..21, or kNoPiece (76)
  uint8_t lastWasPlace;                  // kMoveSlide / kMovePlace / kMovePass (77)
  uint8_t historyCount;                  // valid hashes in history[] (78)
  uint8_t historyHead;                   // ring write index in history[] (79)
  uint32_t history[kRepetitionHistory];  // 96 bytes (80..175)
};

static_assert(sizeof(Game) == 176, "Game wire layout size changed");
static_assert(sizeof(Game) <= 192, "Game must fit linkplay's 192-byte packet");
static_assert(std::is_trivially_copyable<Game>::value, "Game must be trivially copyable for linkplay");
static_assert(std::has_unique_object_representations<Game>::value, "Game must have no padding bytes");

struct Move {
  uint8_t piece = kNoPiece;
  int8_t toQ = 0;
  int8_t toR = 0;
  uint8_t isPlace = kMovePass;

  static constexpr Move place(const uint8_t pieceId, const int8_t q, const int8_t r) {
    return Move{pieceId, q, r, kMovePlace};
  }
  static constexpr Move slide(const uint8_t pieceId, const int8_t q, const int8_t r) {
    return Move{pieceId, q, r, kMoveSlide};
  }
  static constexpr Move pass() { return Move{kNoPiece, 0, 0, kMovePass}; }

  constexpr bool operator==(const Move& o) const {
    return piece == o.piece && toQ == o.toQ && toR == o.toR && isPlace == o.isPlace;
  }
  constexpr bool operator!=(const Move& o) const { return !(*this == o); }
};

struct StackInfo {
  uint8_t height = 0;
  uint8_t pieces[kMaxStack] = {kNoPiece, kNoPiece, kNoPiece, kNoPiece, kNoPiece};  // bottom to top
  uint8_t topPiece() const { return height > 0 ? pieces[height - 1] : kNoPiece; }
  bool hasCoveredQueen(uint8_t& outQueenColor) const {
    if (height < 2) return false;
    for (uint8_t i = 0; i + 1 < height; ++i) {
      if (pieces[i] == kWhiteQueen) {
        outQueenColor = kWhite;
        return true;
      }
      if (pieces[i] == kBlackQueen) {
        outQueenColor = kBlack;
        return true;
      }
    }
    return false;
  }
};

constexpr uint8_t other(const uint8_t color) { return color == kWhite ? kBlack : kWhite; }

constexpr uint8_t pieceColor(const uint8_t pieceId) { return pieceId < kPiecesPerPlayer ? kWhite : kBlack; }

constexpr Bug pieceBug(const uint8_t pieceId) {
  const uint8_t local = pieceId < kPiecesPerPlayer ? pieceId : static_cast<uint8_t>(pieceId - kPiecesPerPlayer);
  if (local == 0) return Bug::Queen;
  if (local <= 2) return Bug::Beetle;
  if (local <= 5) return Bug::Grasshopper;
  if (local <= 7) return Bug::Spider;
  return Bug::Ant;
}

constexpr uint8_t queenId(const uint8_t color) { return color == kWhite ? kWhiteQueen : kBlackQueen; }

constexpr bool over(const Game& g) { return g.winner != kOngoing; }

constexpr const char* bugName(const Bug bug) {
  switch (bug) {
    case Bug::Queen:
      return "QUEEN";
    case Bug::Beetle:
      return "BEETLE";
    case Bug::Grasshopper:
      return "HOPPER";
    case Bug::Spider:
      return "SPIDER";
    case Bug::Ant:
      return "ANT";
    case Bug::Count:
      break;
  }
  return "";
}

constexpr char bugLetter(const Bug bug) {
  switch (bug) {
    case Bug::Queen:
      return 'Q';
    case Bug::Beetle:
      return 'B';
    case Bug::Grasshopper:
      return 'G';
    case Bug::Spider:
      return 'S';
    case Bug::Ant:
      return 'A';
    case Bug::Count:
      break;
  }
  return '?';
}

constexpr const char* levelName(const Level level) {
  switch (level) {
    case Level::Easy:
      return "EASY";
    case Level::Medium:
      return "MEDIUM";
    case Level::Hard:
      return "HARD";
    case Level::Count_:
      break;
  }
  return "MEDIUM";
}

constexpr Level nextLevel(const Level level) {
  switch (level) {
    case Level::Easy:
      return Level::Medium;
    case Level::Medium:
      return Level::Hard;
    case Level::Hard:
      return Level::Easy;
    case Level::Count_:
      break;
  }
  return Level::Medium;
}

constexpr Screen backScreen(const Screen s) {
  switch (s) {
    case Screen::Menu:
      return Screen::Menu;
    case Screen::Settings:
    case Screen::Board:
    case Screen::Result:
    case Screen::HowTo:
      return Screen::Menu;
  }
  return Screen::Menu;
}

constexpr bool leavesApp(const Screen s) { return s == Screen::Menu; }

// Hex Manhattan distance in axial coordinates.
constexpr int hexDist(const int8_t q1, const int8_t r1, const int8_t q2, const int8_t r2) {
  const int dq = static_cast<int>(q1) - static_cast<int>(q2);
  const int dr = static_cast<int>(r1) - static_cast<int>(r2);
  const int ds = -(dq + dr);
  const int adq = dq < 0 ? -dq : dq;
  const int adr = dr < 0 ? -dr : dr;
  const int ads = ds < 0 ? -ds : ds;
  const int m = adq > adr ? adq : adr;
  return m > ads ? m : ads;
}

void reset(Game& g);

bool queenPlaced(const Game& g, uint8_t color);
uint8_t turnsTaken(const Game& g, uint8_t color);
bool mustPlaceQueen(const Game& g, uint8_t color);
int reserveCount(const Game& g, uint8_t color, Bug bug);
uint8_t firstReservePiece(const Game& g, uint8_t color, Bug bug);
int placedCount(const Game& g);

int stackHeight(const Game& g, int8_t q, int8_t r);
uint8_t topPieceAt(const Game& g, int8_t q, int8_t r);
void stackAt(const Game& g, int8_t q, int8_t r, StackInfo& out);

// Number of occupied adjacent hexes (0..6) around color's Queen. Returns 0 if unplaced.
int queenNeighbors(const Game& g, uint8_t color);

// True if lifting pieceId would split the remaining hive into >= 2 components.
// Always false for stacked pieces (level > 0) and when <= 2 occupied hexes exist.
bool breaksHive(const Game& g, uint8_t pieceId);

// Computes all unique occupied hexes and a bitmask of articulation hexes via
// Tarjan's DFS algorithm. Bit i is set iff removing hexes[i] disconnects the hive.
void articulationHexes(const Game& g, HexCoord hexes[kPieceCount], int& hexCount, uint32_t& artMask);

// Generates all legal placement hexes for `color` (empty hexes adjacent only to
// friendly top pieces, or (0,0) on ply 0, or 6 neighbors of White on ply 1).
int generatePlacements(const Game& g, uint8_t color, HexCoord out[kMaxDestinations]);

// Generates all legal destination hexes for an on-board piece `pieceId`.
// Returns 0 if the piece is in reserve, not on top, its owner's Queen is unplaced,
// or lifting it breaks the hive.
int generatePieceMoves(const Game& g, uint8_t pieceId, HexCoord out[kMaxDestinations]);

// Generates all legal moves for `g.toMove`. Emits a single Move::pass() when
// zero placement or movement moves exist and the game is ongoing.
int generateMoves(const Game& g, Move out[kMaxMoves]);

// Low-stack check for whether `g.toMove` has at least one placement or board move.
bool hasNonPassMove(const Game& g);

bool isLegalMove(const Game& g, const Move& m);

// Validates legality and applies `m`. Returns false without modifying `g` if illegal.
bool applyMove(Game& g, const Move& m);

// Fast path for AI search: assumes `m` came from generateMoves(g, ...).
void applyUnchecked(Game& g, const Move& m);

// Canonical, translation-invariant 32-bit position hash (used for 3-fold repetition).
uint32_t positionHash(const Game& g);

// Bounding box of all placed pieces in axial coords. Returns number of placed pieces.
int hiveBounds(const Game& g, int8_t& minQ, int8_t& maxQ, int8_t& minR, int8_t& maxR);

}  // namespace hive
