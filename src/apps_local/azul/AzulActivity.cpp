#include "AzulActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "../Shelf.h"
#include "../player/PlayerName.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxSeed.h"
#include "../ui/ToyboxTheme.h"
#include "AzulAi.h"
#include "AzulSave.h"

namespace {

namespace fui = freeink::ui;

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
constexpr char kSavePath[] = "/.crosspoint/azul.sav";
constexpr char kSaveTempPath[] = "/.crosspoint/azul.sav.tmp";
#endif

}  // namespace

std::unique_ptr<Activity> AzulActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<AzulActivity>(renderer, mappedInput);
}

void AzulActivity::onEnter() {
  Activity::onEnter();
  renderer.setOrientation(GfxRenderer::Orientation::LandscapeCounterClockwise);
  toybox::ensureFonts(renderer);

  seed = toybox::seed();
  aiRng = seed ^ 0x517CC1B7u;
  if (aiRng == 0) aiRng = 1;

  azul::newGame(game, nextSeed(), 0);
  loadSave();

  view = View::Menu;
  howToReturn = View::Menu;
  howToPage = 0;
  menuSelected = -1;
  viewingOpponent = false;
  clearSelection();
  aiThinking = false;
  flashOnNextPaint = true;
  requestUpdate();
}

void AzulActivity::onExit() {
  writeSave();
  link.stop();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  Activity::onExit();
}

uint32_t AzulActivity::nextSeed() {
  seed = seed * 1664525u + 1013904223u;
  return seed == 0 ? 1u : seed;
}

bool AzulActivity::canAct() const {
  if (game.currentPhase() != azul::Phase::Drafting) return false;
  if (viewingOpponent || aiThinking) return false;
  if (inMatch()) {
    return azul::linkAction(game, seat, linkYourTurn()) == azul::LinkAction::Move;
  }
  return game.turn == static_cast<uint8_t>(seat);
}

bool AzulActivity::aiToMove() const {
  if (inMatch()) return false;
  return game.currentPhase() == azul::Phase::Drafting && game.turn != static_cast<uint8_t>(seat);
}

void AzulActivity::clearSelection() {
  hasSelection = false;
  selectedSrc = 0;
  selectedMotif = 0;
}

void AzulActivity::goTo(const View next, const bool fullRefresh) {
  view = next;
  if (fullRefresh) flashOnNextPaint = true;
  requestUpdate();
}

void AzulActivity::beginSoloGame() {
  seat = 0;
  azul::newGame(game, nextSeed(), 0);
  clearSelection();
  viewingOpponent = false;
  aiThinking = false;
  resultRecorded = false;
  inProgress = true;
  writeSave();
  goTo(View::Board, true);
}

void AzulActivity::loadSave() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kSavePath)) return;
  char buffer[azulsave::kMaxLineBytes] = {};
  if (Storage.readFileToBuffer(kSavePath, buffer, sizeof(buffer)) == 0) return;

  azulsave::Save save;
  if (!azulsave::unpack(buffer, save)) {
    LOG_ERR("AZUL", "Save file did not parse; keeping defaults");
    return;
  }

  wins = save.wins;
  losses = save.losses;
  draws = save.draws;
  highScore = save.highScore;
  difficulty = save.difficulty;
  hasHistory = save.hasHistory;
  lastWon = save.lastWon;
  lastScore = save.lastScore;
  lastOppScore = save.lastOppScore;
  for (int r = 0; r < azul::kWallSize; ++r) lastWallMask[r] = save.lastWallMask[r];

  inProgress = save.inProgress;
  if (inProgress) {
    game = save.game;
    seat = save.seat & 1;
    resultRecorded = game.currentPhase() == azul::Phase::GameOver;
    if (resultRecorded) inProgress = false;
  }
#endif
}

void AzulActivity::writeSave() {
  if (inMatch()) return;

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  azulsave::Save save;
  save.wins = wins;
  save.losses = losses;
  save.draws = draws;
  save.highScore = highScore;
  save.difficulty = difficulty;
  save.hasHistory = hasHistory;
  save.lastWon = lastWon;
  save.lastScore = lastScore;
  save.lastOppScore = lastOppScore;
  for (int r = 0; r < azul::kWallSize; ++r) save.lastWallMask[r] = lastWallMask[r];
  save.inProgress = inProgress && game.currentPhase() != azul::Phase::GameOver;
  save.seat = static_cast<uint8_t>(seat & 1);
  save.game = game;

  char line[azulsave::kMaxLineBytes];
  const int bytes = azulsave::pack(save, line, sizeof(line));
  if (bytes <= 0) {
    LOG_ERR("AZUL", "Save line did not fit %d bytes", static_cast<int>(sizeof(line)));
    return;
  }

  if (!Storage.writeFile(kSaveTempPath, String(line))) {
    LOG_ERR("AZUL", "Save temp write failed; keeping previous save");
    Storage.remove(kSaveTempPath);
    return;
  }
  Storage.remove(kSavePath);
  if (!Storage.rename(kSaveTempPath, kSavePath)) {
    LOG_ERR("AZUL", "Save rename failed");
    Storage.remove(kSaveTempPath);
  }
#endif
}

void AzulActivity::recordResult() {
  if (resultRecorded || game.currentPhase() != azul::Phase::GameOver) return;
  resultRecorded = true;
  inProgress = false;

  const int mySeat = seat & 1;
  const int oppSeat = mySeat ^ 1;
  const int myPts = static_cast<int>(game.players[mySeat].score);
  const int oppPts = static_cast<int>(game.players[oppSeat].score);

  if (game.winner == static_cast<uint8_t>(mySeat)) {
    wins++;
    lastWon = true;
  } else if (game.winner == azul::kWinnerDraw) {
    draws++;
    lastWon = false;
  } else {
    losses++;
    lastWon = false;
  }

  if (myPts > highScore) highScore = myPts;
  lastScore = myPts;
  lastOppScore = oppPts;
  for (int r = 0; r < azul::kWallSize; ++r) {
    lastWallMask[r] = game.players[mySeat].wallMask[r];
  }
  hasHistory = true;
}

// --- LinkPlay hooks ---------------------------------------------------------

const char* AzulActivity::linkHeadline() const {
  if (linkPhase() == linkplay::PlayBase::Phase::Searching) return "LOOKING FOR A PLAYER";
  if (game.currentPhase() != azul::Phase::GameOver) return "AZUL";

  const int mySeat = seat & 1;
  const int oppSeat = mySeat ^ 1;
  const unsigned myPts = static_cast<unsigned>(game.players[mySeat].score);
  const unsigned oppPts = static_cast<unsigned>(game.players[oppSeat].score);

  if (game.winner == static_cast<uint8_t>(mySeat)) {
    std::snprintf(headlineBuf, sizeof(headlineBuf), "YOU WIN %u - %u", myPts, oppPts);
  } else if (game.winner == azul::kWinnerDraw) {
    std::snprintf(headlineBuf, sizeof(headlineBuf), "DRAW %u - %u", myPts, oppPts);
  } else {
    char rival[24];
    player::shortName(opponentName(), rival, sizeof(rival));
    if (rival[0] != '\0') {
      std::snprintf(headlineBuf, sizeof(headlineBuf), "%s WINS %u - %u", rival, oppPts, myPts);
    } else {
      std::snprintf(headlineBuf, sizeof(headlineBuf), "THEY WIN %u - %u", oppPts, myPts);
    }
  }
  return headlineBuf;
}

void AzulActivity::onMatchStart(const bool goesFirst) {
  seat = goesFirst ? 0 : 1;
  azul::newGame(game, nextSeed(), 0);
  if (goesFirst) link.play(game);
  clearSelection();
  viewingOpponent = false;
  aiThinking = false;
  resultRecorded = false;
  goTo(View::Board, true);
}

bool AzulActivity::takeOpponentState() {
  azul::Game incoming;
  if (!link.takeOpponent(incoming)) return false;

  game = incoming;
  clearSelection();
  if (game.currentPhase() == azul::Phase::Drafting) {
    if (view != View::HowTo) view = View::Board;
  } else {
    view = View::RoundSummary;
    flashOnNextPaint = true;
  }

  if (azul::linkAction(game, seat, linkYourTurn()) == azul::LinkAction::Pass) {
    link.play(game);
  }
  requestUpdate();
  return true;
}

void AzulActivity::onRematch() { onMatchStart(linkYourTurn()); }

void AzulActivity::onMatchEnded() {
  recordResult();
  goTo(View::RoundSummary, true);
}

void AzulActivity::onLinkEnded() {
  aiThinking = false;
  viewingOpponent = false;
  clearSelection();

  azulsave::Record counted;
  counted.wins = wins;
  counted.losses = losses;
  counted.draws = draws;
  counted.highScore = highScore;
  counted.hasHistory = hasHistory;
  counted.lastWon = lastWon;
  counted.lastScore = lastScore;
  counted.lastOppScore = lastOppScore;
  for (int r = 0; r < azul::kWallSize; ++r) counted.lastWallMask[r] = lastWallMask[r];

  azul::newGame(game, nextSeed(), 0);
  inProgress = false;
  seat = 0;
  loadSave();

  azulsave::Record onCard;
  onCard.wins = wins;
  onCard.losses = losses;
  onCard.draws = draws;
  onCard.highScore = highScore;
  onCard.hasHistory = hasHistory;
  onCard.lastWon = lastWon;
  onCard.lastScore = lastScore;
  onCard.lastOppScore = lastOppScore;
  for (int r = 0; r < azul::kWallSize; ++r) onCard.lastWallMask[r] = lastWallMask[r];

  const azulsave::Record kept = azulsave::recordAfterLink(counted, onCard);
  wins = kept.wins;
  losses = kept.losses;
  draws = kept.draws;
  highScore = kept.highScore;
  hasHistory = kept.hasHistory;
  lastWon = kept.lastWon;
  lastScore = kept.lastScore;
  lastOppScore = kept.lastOppScore;
  for (int r = 0; r < azul::kWallSize; ++r) lastWallMask[r] = kept.lastWallMask[r];

  writeSave();
  goTo(View::Menu, true);
}

// --- Gameplay ---------------------------------------------------------------

void AzulActivity::executeMove(const azul::Move move) {
  if (!azul::applyMove(game, move)) return;
  clearSelection();

  if (inMatch()) {
    link.play(game);
    if (game.currentPhase() == azul::Phase::RoundOver) {
      goTo(View::RoundSummary, true);
    } else if (game.currentPhase() == azul::Phase::GameOver) {
      // LinkActivity invokes onMatchEnded() on the same/next pass.
      requestUpdate();
    } else {
      requestUpdate();
    }
    return;
  }

  if (game.currentPhase() == azul::Phase::GameOver) {
    recordResult();
    writeSave();
    goTo(View::RoundSummary, true);
    return;
  }
  if (game.currentPhase() == azul::Phase::RoundOver) {
    inProgress = true;
    writeSave();
    goTo(View::RoundSummary, true);
    return;
  }

  inProgress = true;
  writeSave();
  aiThinking = aiToMove();
  requestUpdate();
}

void AzulActivity::takeAiTurn() {
  if (!aiToMove()) {
    aiThinking = false;
    return;
  }
  azul::Move move{};
  const bool found = azul::chooseAiMove(game, difficulty, aiRng, move);
  aiThinking = false;
  if (!found) return;
  executeMove(move);
}

void AzulActivity::advanceNextRound() {
  if (game.currentPhase() != azul::Phase::RoundOver) return;
  if (inMatch()) {
    if (azul::linkAction(game, seat, linkYourTurn()) != azul::LinkAction::Deal) return;
    if (!azul::dealNextRound(game)) return;
    link.play(game);
    clearSelection();
    viewingOpponent = false;
    goTo(View::Board, true);
    return;
  }

  if (!azul::dealNextRound(game)) return;
  clearSelection();
  viewingOpponent = false;
  inProgress = true;
  writeSave();
  aiThinking = aiToMove();
  goTo(View::Board, true);
}

void AzulActivity::handleBoardHit(const azului::BoardHit& hit) {
  if (!canAct()) return;

  switch (hit.kind) {
    case azului::BoardHit::Kind::FactoryTile:
    case azului::BoardHit::Kind::CenterMotif:
      if (azul::sourceCount(game, hit.src, hit.motif) <= 0) return;
      if (hasSelection && selectedSrc == hit.src && selectedMotif == hit.motif) {
        clearSelection();
      } else {
        hasSelection = true;
        selectedSrc = hit.src;
        selectedMotif = hit.motif;
      }
      requestUpdate();
      return;

    case azului::BoardHit::Kind::PatternLine:
      if (!hasSelection) return;
      if (!azul::canPlaceOnLine(game.players[seat], selectedMotif, hit.dest)) return;
      executeMove(azul::Move{selectedSrc, selectedMotif, hit.dest});
      return;

    case azului::BoardHit::Kind::FloorLine:
      if (!hasSelection) return;
      executeMove(azul::Move{selectedSrc, selectedMotif, azul::kDestFloor});
      return;

    case azului::BoardHit::Kind::None:
      return;
  }
}

uint32_t AzulActivity::surfaceMeaning() const {
  uint32_t h = paintclock::mixMeaning(paintclock::kMeaningSeed, static_cast<uint32_t>(view));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(seat));
  h = paintclock::mixMeaning(h, viewingOpponent ? 1u : 0u);
  h = paintclock::mixMeaning(h, canAct() ? 1u : 0u);
  h = paintclock::mixMeaning(h, hasSelection ? 1u : 0u);
  h = paintclock::mixMeaning(h, selectedSrc);
  h = paintclock::mixMeaning(h, selectedMotif);
  h = paintclock::mixMeaning(h, game.phase);
  return h;
}

void AzulActivity::gameLoop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view == View::HowTo) {
      goTo(howToReturn);
      return;
    }
    if (view == View::Board && viewingOpponent) {
      viewingOpponent = false;
      requestUpdate();
      return;
    }
    if (view == View::Board && hasSelection) {
      clearSelection();
      requestUpdate();
      return;
    }
    if (inMatch()) {
      leaveLink();
      return;
    }
    if (view == View::Menu) {
      writeSave();
      shelf::leave(renderer, mappedInput);
      return;
    }
    writeSave();
    goTo(View::Menu);
    return;
  }

  // Side keys page the HOW TO PLAY guide in addition to touch PREV/NEXT.
  if (view == View::HowTo) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
        mappedInput.wasReleased(MappedInputManager::Button::Right)) {
      if (howToPage + 1 < azului::kHowToPages) {
        howToPage++;
        requestUpdate();
      }
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
        mappedInput.wasReleased(MappedInputManager::Button::Left)) {
      if (howToPage > 0) {
        howToPage--;
        requestUpdate();
      }
      return;
    }
  }

  // Deferred AI move: one loop pass after human move / new round paint.
  if (view == View::Board && !inMatch()) {
    if (aiThinking) {
      takeAiTurn();
      return;
    }
    if (aiToMove()) {
      aiThinking = true;
      requestUpdate();
      return;
    }
  }

  fui::InputSnapshot input;
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasScreenTapped(tapX, tapY)) {
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
  }
  if (!input.touchReleased || !interactionsReady) return;

  // Registered chrome buttons first (header chips, menu rows, summary pills, how-to nav).
  const fui::ActionEvent event = interactions.route(input);
  if (event.action != fui::NO_ACTION) {
    switch (event.action) {
      case azului::ActionMenuRow:
        switch (static_cast<azului::MenuRow>(event.value)) {
          case azului::MenuRow::Resume:
            if (inProgress && game.currentPhase() != azul::Phase::GameOver) {
              viewingOpponent = false;
              clearSelection();
              aiThinking = false;
              goTo(game.currentPhase() == azul::Phase::RoundOver ? View::RoundSummary : View::Board, true);
            } else {
              beginSoloGame();
            }
            return;
          case azului::MenuRow::NewGame:
            beginSoloGame();
            return;
          case azului::MenuRow::Difficulty:
            difficulty = azul::nextDifficulty(difficulty);
            writeSave();
            requestUpdate();
            return;
          case azului::MenuRow::PlayNearby:
            enterLink(linkplay::GameId::Azul);
            return;
          case azului::MenuRow::HowToPlay:
            howToReturn = View::Menu;
            howToPage = 0;
            goTo(View::HowTo);
            return;
          case azului::MenuRow::Count:
            return;
        }
        return;

      case azului::ActionToggleView:
        viewingOpponent = !viewingOpponent;
        if (viewingOpponent) clearSelection();
        requestUpdate();
        return;

      case azului::ActionOpenHowTo:
        howToReturn = view;
        howToPage = 0;
        goTo(View::HowTo);
        return;

      case azului::ActionNextRound:
        advanceNextRound();
        return;

      case azului::ActionPlayAgain:
        if (inMatch()) {
          proposeRematch();
        } else {
          beginSoloGame();
        }
        return;

      case azului::ActionBackToMenu:
        if (inMatch()) {
          leaveLink();
        } else {
          goTo(View::Menu, true);
        }
        return;

      case azului::ActionHowToPrev:
        if (howToPage > 0) {
          howToPage--;
          requestUpdate();
        }
        return;

      case azului::ActionHowToNext:
        if (howToPage + 1 < azului::kHowToPages) {
          howToPage++;
          requestUpdate();
        } else {
          goTo(howToReturn);
        }
        return;

      default:
        return;
    }
  }

  // Geometry-hit-tested play surface, gated by SurfaceGate.
  if (view == View::Board) {
    const azului::BoardHit hit = boardLayout.hitTest(tapX, tapY);
    if (hit.kind != azului::BoardHit::Kind::None) {
      if (!surfaceRevealed()) return;
      handleBoardHit(hit);
    }
  }
}

void AzulActivity::gameRender() {
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, toybox::toyboxFaces());
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions);

  // Built once as a static rather than copied on the render task's stack.
  static const fui::ThemeTokens tokens = [] {
    fui::ThemeTokens t = toybox::themeTokens();
    t.headerHeight = azului::kHeaderBand;
    return t;
  }();
  toybox::Screen screen(frame, tokens);

  player::shortName(inMatch() ? opponentName() : nullptr, theirShortName, sizeof(theirShortName));

  switch (view) {
    case View::Menu: {
      azului::MenuModel model;
      model.inProgress = inProgress && game.currentPhase() != azul::Phase::GameOver;
      model.resumeRound = game.round;
      model.resumeMyScore = game.players[seat & 1].score;
      model.resumeOppScore = game.players[(seat & 1) ^ 1].score;
      model.difficulty = difficulty;
      model.wins = wins;
      model.losses = losses;
      model.draws = draws;
      model.highScore = highScore;
      model.hasHistory = hasHistory;
      model.lastWon = lastWon;
      model.lastScore = lastScore;
      model.lastOppScore = lastOppScore;
      model.selected = menuSelected;
      if (model.inProgress) {
        model.ornamentLive = true;
        for (int r = 0; r < azul::kWallSize; ++r) model.ornamentWall[r] = game.players[seat & 1].wallMask[r];
      } else if (hasHistory) {
        model.ornamentLive = false;
        for (int r = 0; r < azul::kWallSize; ++r) model.ornamentWall[r] = lastWallMask[r];
      }
      azului::buildMenu(screen, model);
      break;
    }

    case View::Board: {
      azului::BoardModel model;
      model.game = &game;
      model.seat = seat;
      model.viewingOpponent = viewingOpponent;
      model.canAct = canAct();
      model.aiThinking = aiThinking;
      model.inLink = inMatch();
      model.opponentShortName = inMatch() ? theirShortName : nullptr;
      model.opponentFaceName = inMatch() ? opponentName() : nullptr;
      model.hasSelection = hasSelection;
      model.selectedSrc = selectedSrc;
      model.selectedMotif = selectedMotif;
      azului::buildBoard(screen, model, boardLayout);
      break;
    }

    case View::RoundSummary: {
      azului::RoundSummaryModel model;
      model.game = &game;
      model.seat = seat;
      model.isGameOver = game.currentPhase() == azul::Phase::GameOver;
      model.inLink = inMatch();
      model.waitingForOpponentDeal =
          inMatch() && !model.isGameOver && azul::linkAction(game, seat, linkYourTurn()) != azul::LinkAction::Deal;
      model.opponentShortName = inMatch() ? theirShortName : nullptr;
      model.opponentFaceName = inMatch() ? opponentName() : nullptr;
      azului::buildRoundSummary(screen, model);
      break;
    }

    case View::HowTo: {
      azului::HowToModel model;
      model.page = howToPage;
      azului::buildHowTo(screen, model);
      break;
    }
  }

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Azul");

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(flashOnNextPaint ? HalDisplay::FULL_REFRESH : HalDisplay::FAST_REFRESH);
  flashOnNextPaint = false;
}
