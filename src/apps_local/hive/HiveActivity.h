#pragma once

// Thin Activity wrapper for Hive (Solo vs AI, 2-Player pass-and-play, and
// 2-Player Play Nearby via linkplay::LinkActivity).

#include <memory>

#include "../link/LinkActivity.h"
#include "../ui/ToyboxScreen.h"
#include "HiveAi.h"
#include "HiveCore.h"
#include "HiveSave.h"

class HiveActivity final : public linkplay::LinkActivity {
 public:
  HiveActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : linkplay::LinkActivity("Hive", renderer, mappedInput) {}
  ~HiveActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;

  bool preventAutoSleep() override { return thinking || linkplay::LinkActivity::preventAutoSleep(); }

 protected:
  linkplay::PlayBase& linkState() override { return play; }
  const linkplay::PlayBase& linkState() const override { return play; }
  const char* linkGameTitle() const override { return "HIVE"; }
  const char* linkHeadline() const override;
  void onMatchStart(bool goesFirst) override;
  bool takeOpponentState() override;
  void onRematch() override;
  void onLinkEnded() override;
  bool matchGameOver() const override { return hive::over(game); }
  void onMatchEnded() override;
  void gameLoop() override;
  void gameRender() override;

 private:
  void beginSoloGame();
  void takeComputerTurn();
  void clearSelection();
  void handleHexTapped(int8_t q, int8_t r, bool confirmRequired);
  void commitMove(const hive::Move& m);
  bool isForcedPass() const;
  void recordResult();
  void loadSave();
  void writeSave();
  void goTo(hive::Screen next);
  bool myMove() const;
  bool computerToMove() const;

  uint32_t surfaceMeaning() const override;

  hive::Screen screen = hive::Screen::Menu;
  hive::Screen howToReturn = hive::Screen::Menu;
  int howToPage = 0;

  hive::Game game{};
  int menuSelected = -1;
  int settingsSelected = -1;

  hive::Opponent opponent = hive::Opponent::Computer;
  hive::Level level = hive::Level::Medium;
  uint8_t playAs = hive::kWhite;
  uint8_t seat = hive::kWhite;

  // Board interaction state.
  int panCol = 0;
  int panRow = 0;
  int selectedReserveBug = -1;
  uint8_t selectedBoardPiece = hive::kNoPiece;
  hive::HexCoord legalDests[hive::kMaxDestinations] = {};
  int legalDestCount = 0;
  bool hasAimed = false;
  hive::HexCoord aimed{0, 0};
  bool hasInspected = false;
  hive::HexCoord inspected{0, 0};

  // Deferred AI search flag (set before repaint, executed one loop pass later).
  bool thinking = false;
  uint32_t seed = 0x9E3779B9u;

  char theirShortName[24] = {};

  // Persistent stats & ornament.
  int wins = 0;
  int losses = 0;
  int draws = 0;
  bool hasHistory = false;
  uint8_t lastResult = hivesave::kLastLoss;
  hive::PiecePos lastPieces[hive::kPieceCount] = {};
  bool inProgress = false;
  bool resultRecorded = false;

  // Heap-allocated once in onEnter() via makeUniqueNoThrow, freed in onExit().
  std::unique_ptr<hiveai::Workspace> aiWorkspace;

  linkplay::Play<hive::Game> play;
};
