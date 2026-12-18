#pragma once

// Freestanding Toybox screen builders for Azul (Landscape 800x480).
// No GfxRenderer, no Activity, no storage: every screen can be built and
// hit-tested inside host-tests/azul/ and host-tests/ui/.

#include <cstdint>

#include "../ui/ToyboxScreen.h"
#include "AzulCore.h"

namespace azului {

namespace fui = freeink::ui;

// Landscape header band height, matching Solitaire's 56px slim band.
inline constexpr int16_t kHeaderBand = 56;

// Semantic actions routed through toybox::Interactions (kept well below 200,
// which belongs to LinkScreens).
enum : fui::ActionId {
  ActionMenuRow = 1,       // value is MenuRow
  ActionToggleView = 2,    // toggle viewing own board vs opponent board
  ActionOpenHowTo = 3,     // open HOW TO PLAY from header chip
  ActionNextRound = 4,     // deal next round from RoundOver summary
  ActionPlayAgain = 5,     // start fresh game / propose rematch
  ActionBackToMenu = 6,    // return to menu / leave link
  ActionHowToPrev = 7,     // previous rules page
  ActionHowToNext = 8,     // next rules page
};

enum class MenuRow : int {
  Resume = 0,
  NewGame = 1,
  Difficulty = 2,
  PlayNearby = 3,
  HowToPlay = 4,
  Count = 5,
};

struct MenuModel {
  bool inProgress = false;
  int resumeRound = 1;
  int resumeMyScore = 0;
  int resumeOppScore = 0;
  azul::Difficulty difficulty = azul::Difficulty::Medium;
  int wins = 0;
  int losses = 0;
  int draws = 0;
  int highScore = 0;
  bool hasHistory = false;
  bool lastWon = false;
  int lastScore = 0;
  int lastOppScore = 0;
  // Data-carrying ornament: 5x5 wall from current game or last finished game.
  uint8_t ornamentWall[azul::kWallSize] = {};
  bool ornamentLive = false;
  int selected = -1;
};

int menuRowCount(const MenuModel& model);
MenuRow menuRowAt(const MenuModel& model, int visibleIndex);
void buildMenu(toybox::Screen& screen, const MenuModel& model);

// Shared geometry produced by buildBoard() and consumed by hitTest().
struct BoardHit {
  enum class Kind : uint8_t {
    None = 0,
    FactoryTile = 1,
    CenterMotif = 2,
    PatternLine = 3,
    FloorLine = 4,
  };
  Kind kind = Kind::None;
  uint8_t src = 0;    // 0..4 factory or kSourceCenter
  uint8_t motif = 0;  // 0..4 motif
  uint8_t dest = 0;   // 0..4 pattern line or kDestFloor
};

struct BoardLayout {
  fui::Rect factoryDish[azul::kFactoryCount] = {};
  fui::Rect factorySlot[azul::kFactoryCount][azul::kFactorySize] = {};
  uint8_t factorySlotMotif[azul::kFactoryCount][azul::kFactorySize] = {};

  fui::Rect centerBox = {};
  fui::Rect centerPile[azul::kMotifCount] = {};
  bool centerPilePresent[azul::kMotifCount] = {};

  fui::Rect patternLine[azul::kPatternLines] = {};
  fui::Rect wallGrid = {};
  fui::Rect floorBox = {};

  BoardHit hitTest(int x, int y) const;
};

struct BoardModel {
  const azul::Game* game = nullptr;
  int seat = 0;  // local player seat (0 or 1)
  bool viewingOpponent = false;
  bool canAct = false;
  bool aiThinking = false;
  bool inLink = false;
  // Shortened opponent name for status strip, or nullptr in solo.
  const char* opponentShortName = nullptr;
  // Full opponent name for Link avatar face, or nullptr in solo.
  const char* opponentFaceName = nullptr;

  bool hasSelection = false;
  uint8_t selectedSrc = 0;
  uint8_t selectedMotif = 0;
};

void buildBoard(toybox::Screen& screen, const BoardModel& model, BoardLayout& layout);

struct RoundSummaryModel {
  const azul::Game* game = nullptr;
  int seat = 0;
  bool isGameOver = false;
  bool inLink = false;
  bool waitingForOpponentDeal = false;
  const char* opponentShortName = nullptr;
  const char* opponentFaceName = nullptr;
};

void buildRoundSummary(toybox::Screen& screen, const RoundSummaryModel& model);

struct HowToModel {
  int page = 0;
};

constexpr int kHowToPages = 5;
void buildHowTo(toybox::Screen& screen, const HowToModel& model);

// Draws one Azulejo motif tile (0..4) into `rect`. Exported so tests and
// link rematch art can reuse the exact same motif renderer.
void drawMotifTile(toybox::Screen& screen, const fui::Rect& rect, uint8_t motif, bool selected = false);

// Draws a mini 5x5 Azulejo wall into `bounds`. Used on the front-door ornament
// and round summary.
void drawMiniWall(toybox::Screen& screen, const fui::Rect& bounds, const uint8_t wallMask[azul::kWallSize],
                  uint8_t highlightRowMask = 0);

}  // namespace azului
