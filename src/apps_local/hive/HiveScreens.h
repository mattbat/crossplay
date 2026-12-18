#pragma once

// Freestanding Hive screens (Menu, Settings, Board, Result, HowTo).
// No GfxRenderer, no Activity, no storage -- fully host-testable against a
// fake DrawTarget via host-tests/hive and host-tests/ui.

#include <cstdint>

#include "../ui/ToyboxScreen.h"
#include "HiveCore.h"

namespace hiveui {

namespace fui = freeink::ui;

enum : fui::ActionId {
  ActionMenuRow = 1,
  ActionSettingsRow = 2,
  ActionAgain = 3,
  ActionDone = 4,
  ActionHowTo = 5,
  ActionHowToPrev = 6,
  ActionHowToNext = 7,
  ActionReserveBug = 8,
  ActionPass = 9,
  ActionPanLeft = 10,
  ActionPanUp = 11,
  ActionPanDown = 12,
  ActionPanRight = 13,
  ActionCenter = 14,
};

enum class MenuRow : int { Play = 0, PlayNearby, HowToPlay, Settings, Count };
enum class SettingsRow : int { Opponent = 0, Level, PlayAs, Count };

constexpr int kHowToPages = 5;

// Flat-top hexagon geometry for a given viewport.
// `a` is half a flat edge (hex width = 4*a); `h` is half the vertical pitch
// (hex height = 2*h, with h ~= sqrt(3)*a).
struct HexLayout {
  fui::Rect viewport{};
  int16_t cx0 = 0;
  int16_t cy0 = 0;
  int16_t a = 15;
  int16_t h = 26;
  bool pannedOrClipped = false;
};

constexpr int16_t kBoardMinHexA = 11;  // 44px wide legible floor
constexpr int16_t kBoardMaxHexA = 19;  // 76px wide early-game size
constexpr int16_t kConfirmThresholdA = 13;

constexpr bool needsConfirm(const HexLayout& layout) { return layout.a <= kConfirmThresholdA; }

struct MenuModel {
  const char* nearbyName = nullptr;
  int selected = -1;
  bool inProgress = false;
  int moveNumber = 0;
  bool hasHistory = false;
  uint8_t lastResult = 0;  // 0=loss, 1=win, 2=draw
  const hive::PiecePos* ornamentPieces = nullptr;
  int wins = 0;
  int losses = 0;
  int draws = 0;
};

struct SettingsModel {
  int selected = -1;
  hive::Opponent opponent = hive::Opponent::Computer;
  hive::Level level = hive::Level::Medium;
  uint8_t playAs = hive::kWhite;
};

struct BoardModel {
  hive::Game game{};
  uint8_t seat = hive::kWhite;
  bool sharedDevice = false;
  bool yourTurn = true;
  bool thinking = false;
  bool forcedPass = false;
  const char* opponentName = nullptr;   // full name for linkui::withOpponentFace
  const char* shortOpponent = nullptr;  // short name for status text

  // Pan offset in hex steps (horizontal cols, vertical rows).
  int panCol = 0;
  int panRow = 0;

  // Selection state: either a reserve bug (0..4) or an on-board piece (0..21).
  int selectedReserveBug = -1;
  uint8_t selectedBoardPiece = hive::kNoPiece;

  // Legal destination hexes for the current selection.
  hive::HexCoord legalDests[hive::kMaxDestinations] = {};
  int legalDestCount = 0;

  // Aimed destination hex (used for two-tap confirm when zoomed out).
  bool hasAimed = false;
  hive::HexCoord aimed{0, 0};

  // Optional inspected stack hex (shows stack composition in status bar).
  bool hasInspected = false;
  hive::HexCoord inspected{0, 0};
};

struct ResultModel {
  hive::Game game{};
  uint8_t seat = hive::kWhite;
  bool sharedDevice = false;
  const char* shortOpponent = nullptr;
};

struct HowToModel {
  int page = 0;
  bool fromGame = false;
};

// Shared geometry functions (drawing and hit-testing call the exact same math).
fui::Rect boardViewportRect(const fui::DeviceContext& device);
fui::Rect resultViewportRect(const fui::DeviceContext& device);

HexLayout computeHexLayout(const fui::Rect& viewport, const hive::PiecePos pieces[hive::kPieceCount], int panCol,
                           int panRow, bool includeHalo, int16_t minA, int16_t maxA);

void hexCentre(const HexLayout& layout, int8_t q, int8_t r, int16_t& cx, int16_t& cy);
bool pixelToHex(const HexLayout& layout, int x, int y, int8_t& q, int8_t& r);

void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildSettings(toybox::Screen& screen, const SettingsModel& model);
void buildBoard(toybox::Screen& screen, const BoardModel& model);
void buildResult(toybox::Screen& screen, const ResultModel& model);
void buildHowTo(toybox::Screen& screen, const HowToModel& model);

}  // namespace hiveui
