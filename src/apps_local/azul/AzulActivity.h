#pragma once

// Thin device activity for Azul (Landscape 800x480, Solo vs AI + 2P Play Nearby).
// Inherits linkplay::LinkActivity for shared pairing, disconnect, rematch, and
// sleep-suppression lifecycle.

#include <memory>

#include "../link/LinkActivity.h"
#include "AzulCore.h"
#include "AzulScreens.h"

class AzulActivity final : public linkplay::LinkActivity {
 public:
  AzulActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : linkplay::LinkActivity("Azul", renderer, mappedInput) {}
  ~AzulActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;

  bool preventAutoSleep() override { return aiThinking || linkplay::LinkActivity::preventAutoSleep(); }

 protected:
  linkplay::PlayBase& linkState() override { return link; }
  const linkplay::PlayBase& linkState() const override { return link; }
  const char* linkGameTitle() const override { return "AZUL"; }
  const char* linkHeadline() const override;
  void onMatchStart(bool goesFirst) override;
  bool takeOpponentState() override;
  void onRematch() override;
  void onLinkEnded() override;
  bool matchGameOver() const override { return game.currentPhase() == azul::Phase::GameOver; }
  void onMatchEnded() override;
  void gameLoop() override;
  void gameRender() override;

 private:
  enum class View : uint8_t {
    Menu = 0,
    Board = 1,
    RoundSummary = 2,
    HowTo = 3,
  };

  uint32_t nextSeed();
  bool canAct() const;
  bool aiToMove() const;
  void clearSelection();
  void goTo(View next, bool fullRefresh = false);
  void beginSoloGame();
  void takeAiTurn();
  void handleBoardHit(const azului::BoardHit& hit);
  void executeMove(azul::Move move);
  void advanceNextRound();
  void recordResult();
  void loadSave();
  void writeSave();

  uint32_t surfaceMeaning() const override;

  View view = View::Menu;
  View howToReturn = View::Menu;
  int howToPage = 0;
  int menuSelected = -1;

  azul::Game game{};
  azul::Difficulty difficulty = azul::Difficulty::Medium;
  int seat = 0;

  bool viewingOpponent = false;
  bool hasSelection = false;
  uint8_t selectedSrc = 0;
  uint8_t selectedMotif = 0;
  bool aiThinking = false;
  bool flashOnNextPaint = false;

  uint32_t seed = 0x9E3779B9u;
  uint32_t aiRng = 0xA5A55A5Au;

  int wins = 0;
  int losses = 0;
  int draws = 0;
  int highScore = 0;
  bool hasHistory = false;
  bool lastWon = false;
  int lastScore = 0;
  int lastOppScore = 0;
  uint8_t lastWallMask[azul::kWallSize] = {};
  bool inProgress = false;
  bool resultRecorded = false;

  azului::BoardLayout boardLayout{};
  mutable char headlineBuf[40] = {};
  char theirShortName[24] = {};

  linkplay::Play<azul::Game> link;
};
