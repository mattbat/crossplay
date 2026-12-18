#include "HiveActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include "../Shelf.h"
#include "../player/PlayerName.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"
#include "HiveScreens.h"

namespace {

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
constexpr char kSavePath[] = "/.crosspoint/hive.sav";
constexpr char kSaveTempPath[] = "/.crosspoint/hive.sav.tmp";
#endif

constexpr int kMaxPan = 12;

int clampPan(const int v) {
  if (v < -kMaxPan) return -kMaxPan;
  if (v > kMaxPan) return kMaxPan;
  return v;
}

}  // namespace

std::unique_ptr<Activity> HiveActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<HiveActivity>(renderer, mappedInput);
}

void HiveActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  screen = hive::Screen::Menu;
  howToReturn = hive::Screen::Menu;
  howToPage = 0;
  menuSelected = -1;
  settingsSelected = -1;
  hive::reset(game);
  for (int i = 0; i < hive::kPieceCount; ++i) {
    lastPieces[i] = hive::PiecePos{0, 0, hive::kInReserve};
  }
  clearSelection();
  loadSave();

  aiWorkspace = makeUniqueNoThrow<hiveai::Workspace>();
  if (!aiWorkspace) {
    LOG_ERR("HIVE", "OOM allocating AI workspace (%u bytes); falling back to 1-ply scan",
            static_cast<unsigned>(sizeof(hiveai::Workspace)));
  }

  seed ^= static_cast<uint32_t>(millis()) * 2654435761u;
  if (seed == 0) seed = 0x9E3779B9u;
  requestUpdate();
}

void HiveActivity::onExit() {
  writeSave();
  aiWorkspace.reset();
  Activity::onExit();
}

void HiveActivity::clearSelection() {
  selectedReserveBug = -1;
  selectedBoardPiece = hive::kNoPiece;
  legalDestCount = 0;
  hasAimed = false;
  hasInspected = false;
}

void HiveActivity::loadSave() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kSavePath)) return;
  char buffer[hivesave::kMaxLineBytes] = {};
  if (Storage.readFileToBuffer(kSavePath, buffer, sizeof(buffer)) == 0) return;

  hivesave::Save save;
  if (!hivesave::unpack(buffer, save)) {
    LOG_ERR("HIVE", "Save file did not parse; keeping defaults");
    return;
  }
  wins = save.wins;
  losses = save.losses;
  draws = save.draws;
  opponent = save.opponent;
  level = save.level;
  playAs = save.playAs;
  seat = playAs;
  hasHistory = save.hasHistory;
  lastResult = save.lastResult;
  for (int i = 0; i < hive::kPieceCount; ++i) lastPieces[i] = save.lastPieces[i];
  inProgress = save.inProgress;
  if (inProgress) {
    game = save.game;
    seat = save.seat;
    resultRecorded = false;
  }
#endif
}

void HiveActivity::writeSave() {
  if (inMatch()) return;

#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  hivesave::Save save;
  save.wins = wins;
  save.losses = losses;
  save.draws = draws;
  save.opponent = opponent;
  save.level = level;
  save.playAs = playAs;
  save.hasHistory = hasHistory;
  save.lastResult = lastResult;
  for (int i = 0; i < hive::kPieceCount; ++i) save.lastPieces[i] = lastPieces[i];
  save.inProgress = inProgress;
  save.seat = seat;
  save.game = game;

  char line[hivesave::kMaxLineBytes];
  const int bytes = hivesave::pack(save, line, sizeof(line));
  if (bytes <= 0) {
    LOG_ERR("HIVE", "Save line did not fit %d bytes", static_cast<int>(sizeof(line)));
    return;
  }

  if (!Storage.writeFile(kSaveTempPath, String(line))) {
    LOG_ERR("HIVE", "Save temp write failed; keeping existing save");
    Storage.remove(kSaveTempPath);
    return;
  }
  Storage.remove(kSavePath);
  if (!Storage.rename(kSaveTempPath, kSavePath)) {
    LOG_ERR("HIVE", "Save rename failed");
    Storage.remove(kSaveTempPath);
  }
#endif
}

void HiveActivity::goTo(const hive::Screen next) {
  screen = next;
  requestUpdate();
}

bool HiveActivity::myMove() const {
  if (inMatch()) return linkYourTurn();
  if (opponent == hive::Opponent::Human) return true;
  return game.toMove == seat;
}

bool HiveActivity::computerToMove() const {
  if (inMatch()) return false;
  if (opponent != hive::Opponent::Computer) return false;
  return !hive::over(game) && game.toMove != seat;
}

bool HiveActivity::isForcedPass() const {
  if (hive::over(game)) return false;
  return !hive::hasNonPassMove(game);
}

void HiveActivity::beginSoloGame() {
  hive::reset(game);
  seat = (opponent == hive::Opponent::Computer) ? playAs : hive::kWhite;
  panCol = 0;
  panRow = 0;
  clearSelection();
  resultRecorded = false;
  inProgress = true;
  thinking = false;
  writeSave();
  goTo(hive::Screen::Board);
}

void HiveActivity::recordResult() {
  if (resultRecorded) return;
  resultRecorded = true;

  if (game.winner == hive::kDraw) {
    ++draws;
    lastResult = hivesave::kLastDraw;
  } else {
    const bool won =
        (opponent == hive::Opponent::Human && !inMatch()) ? (game.winner == hive::kWhite) : (game.winner == seat);
    if (won) {
      ++wins;
      lastResult = hivesave::kLastWin;
    } else {
      ++losses;
      lastResult = hivesave::kLastLoss;
    }
  }
  for (int i = 0; i < hive::kPieceCount; ++i) lastPieces[i] = game.pieces[i];
  hasHistory = true;
}

void HiveActivity::commitMove(const hive::Move& m) {
  if (!hive::applyMove(game, m)) return;
  clearSelection();

  if (inMatch()) {
    play.play(game);
  } else {
    inProgress = !hive::over(game);
    writeSave();
  }

  if (hive::over(game)) {
    inProgress = false;
    if (!inMatch()) {
      recordResult();
      writeSave();
      goTo(hive::Screen::Result);
      return;
    }
    requestUpdate();
    return;
  }

  thinking = computerToMove();
  requestUpdate();
}

void HiveActivity::takeComputerTurn() {
  if (!computerToMove()) {
    thinking = false;
    return;
  }
  const hive::Game snapshot = game;
  const hiveai::Settings cfg = hiveai::settingsFor(level);
  hiveai::Stats stats{};
  seed = seed * 1664525u + 1013904223u;
  const hive::Move move = hiveai::chooseMove(snapshot, cfg, seed, aiWorkspace.get(), &stats);
  thinking = false;

  LOG_INF("HIVE", "AI level=%d depth=%d nodes=%u score=%d ply=%u", static_cast<int>(level), stats.completedDepth,
          static_cast<unsigned>(stats.nodes), stats.bestScore, static_cast<unsigned>(game.ply));

  if (!hive::applyMove(game, move)) {
    LOG_ERR("HIVE", "AI produced illegal move; picking first legal move");
    hive::Move fallback[hive::kMaxMoves];
    const int n = hive::generateMoves(game, fallback);
    if (n > 0) hive::applyMove(game, fallback[0]);
  }
  clearSelection();

  if (hive::over(game)) {
    inProgress = false;
    recordResult();
    writeSave();
    goTo(hive::Screen::Result);
    return;
  }

  inProgress = true;
  writeSave();
  requestUpdate();
}

void HiveActivity::handleHexTapped(const int8_t q, const int8_t r, const bool confirmRequired) {
  const hive::HexCoord tapped{q, r};

  // 1. If a destination is currently highlighted and tapped -> aim or commit.
  if (myMove() && !thinking && (selectedReserveBug >= 0 || selectedBoardPiece != hive::kNoPiece)) {
    bool isDest = false;
    for (int i = 0; i < legalDestCount; ++i) {
      if (legalDests[i] == tapped) {
        isDest = true;
        break;
      }
    }
    if (isDest) {
      if (confirmRequired && (!hasAimed || aimed != tapped)) {
        hasAimed = true;
        aimed = tapped;
        hasInspected = false;
        requestUpdate();
        return;
      }
      if (selectedReserveBug >= 0) {
        const uint8_t pid =
            hive::firstReservePiece(game, game.toMove, static_cast<hive::Bug>(selectedReserveBug));
        if (pid != hive::kNoPiece) {
          commitMove(hive::Move::place(pid, q, r));
          return;
        }
      } else if (selectedBoardPiece != hive::kNoPiece) {
        commitMove(hive::Move::slide(selectedBoardPiece, q, r));
        return;
      }
    }
  }

  // 2. Otherwise inspect stack or select a friendly board bug.
  const bool hadAnyVisual = (selectedReserveBug >= 0 || selectedBoardPiece != hive::kNoPiece || hasAimed || hasInspected);
  hasAimed = false;

  const int height = hive::stackHeight(game, q, r);
  const uint8_t top = hive::topPieceAt(game, q, r);

  if (top != hive::kNoPiece && myMove() && !thinking && hive::pieceColor(top) == game.toMove &&
      hive::queenPlaced(game, game.toMove) && !hive::mustPlaceQueen(game, game.toMove)) {
    if (selectedBoardPiece == top) {
      // Second tap on same piece: toggle off (or show stack info if stacked).
      clearSelection();
      if (height >= 2) {
        hasInspected = true;
        inspected = tapped;
      }
      requestUpdate();
      return;
    }

    hive::HexCoord dests[hive::kMaxDestinations];
    const int n = hive::generatePieceMoves(game, top, dests);
    if (n > 0) {
      selectedBoardPiece = top;
      selectedReserveBug = -1;
      legalDestCount = n;
      for (int i = 0; i < n; ++i) legalDests[i] = dests[i];
      hasInspected = (height >= 2);
      inspected = tapped;
      requestUpdate();
      return;
    }
  }

  // Tapping any stacked hex (friendly pinned or opponent) shows stack layers.
  if (height >= 2) {
    clearSelection();
    hasInspected = true;
    inspected = tapped;
    requestUpdate();
    return;
  }

  if (hadAnyVisual) {
    clearSelection();
    requestUpdate();
  }
}

const char* HiveActivity::linkHeadline() const {
  if (linkPhase() == linkplay::PlayBase::Phase::Searching) return "LOOKING FOR A PLAYER";
  if (!hive::over(game)) return "HIVE";
  if (game.winner == hive::kDraw) return "DRAW";
  return game.winner == seat ? "YOU WIN" : "THEY WIN";
}

void HiveActivity::onMatchStart(const bool goesFirst) {
  seat = goesFirst ? hive::kWhite : hive::kBlack;
  hive::reset(game);
  panCol = 0;
  panRow = 0;
  clearSelection();
  resultRecorded = false;
  thinking = false;
  goTo(hive::Screen::Board);
}

bool HiveActivity::takeOpponentState() {
  if (!play.takeOpponent(game)) return false;
  clearSelection();
  return true;
}

void HiveActivity::onRematch() { onMatchStart(play.goesFirst()); }

void HiveActivity::onLinkEnded() {
  thinking = false;
  hive::reset(game);
  clearSelection();
  panCol = 0;
  panRow = 0;
  inProgress = false;
  seat = playAs;

  hivesave::Record counted;
  counted.wins = wins;
  counted.losses = losses;
  counted.draws = draws;
  counted.hasHistory = hasHistory;
  counted.lastResult = lastResult;
  hive::PiecePos countedPieces[hive::kPieceCount];
  for (int i = 0; i < hive::kPieceCount; ++i) countedPieces[i] = lastPieces[i];

  loadSave();

  hivesave::Record onCard;
  onCard.wins = wins;
  onCard.losses = losses;
  onCard.draws = draws;
  onCard.hasHistory = hasHistory;
  onCard.lastResult = lastResult;

  const hivesave::Record kept = hivesave::recordAfterLink(counted, onCard);
  wins = kept.wins;
  losses = kept.losses;
  draws = kept.draws;
  hasHistory = kept.hasHistory;
  lastResult = kept.lastResult;
  if (kept.wins == counted.wins && kept.losses == counted.losses && kept.draws == counted.draws) {
    for (int i = 0; i < hive::kPieceCount; ++i) lastPieces[i] = countedPieces[i];
  }
  writeSave();
  goTo(hive::Screen::Menu);
}

void HiveActivity::onMatchEnded() {
  recordResult();
  goTo(hive::Screen::Result);
}

uint32_t HiveActivity::surfaceMeaning() const {
  uint32_t m = paintclock::mixMeaning(paintclock::kMeaningSeed, static_cast<uint32_t>(screen));
  m = paintclock::mixMeaning(m, seat);
  m = paintclock::mixMeaning(m, myMove() && !hive::over(game) ? 1u : 0u);
  m = paintclock::mixMeaning(m, static_cast<uint32_t>(panCol + 64));
  m = paintclock::mixMeaning(m, static_cast<uint32_t>(panRow + 64));
  return m;
}

void HiveActivity::gameLoop() {
  namespace fui = freeink::ui;

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (screen == hive::Screen::HowTo) {
      goTo(howToReturn);
      return;
    }
    if (inMatch()) {
      leaveLink();
      return;
    }
    if (hive::leavesApp(screen)) {
      writeSave();
      shelf::leave(renderer, mappedInput);
      return;
    }
    goTo(hive::backScreen(screen));
    return;
  }

  // Side keys page the HOW TO PLAY guide.
  if (screen == hive::Screen::HowTo) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Up) && howToPage > 0) {
      --howToPage;
      requestUpdate();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Down) && howToPage + 1 < hiveui::kHowToPages) {
      ++howToPage;
      requestUpdate();
      return;
    }
  }

  if (screen == hive::Screen::Board) {
    if (inMatch()) {
      if (!linkYourTurn()) {
        if (takeOpponentState()) requestUpdate();
        return;
      }
    } else if (thinking) {
      // Deferred by one loop pass so THINKING and the human's move repaint first.
      takeComputerTurn();
      return;
    } else if (computerToMove()) {
      thinking = true;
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

  // Board hexes are hit-tested arithmetically against the exact viewport/layout.
  if (screen == hive::Screen::Board) {
    const fui::DeviceContext device = toybox::makeTarget(renderer).deviceContext();
    const fui::Rect vp = hiveui::boardViewportRect(device);
    const hiveui::HexLayout layout = hiveui::computeHexLayout(vp, game.pieces, panCol, panRow, true,
                                                              hiveui::kBoardMinHexA, hiveui::kBoardMaxHexA);
    int8_t q = 0;
    int8_t r = 0;
    if (hiveui::pixelToHex(layout, tapX, tapY, q, r)) {
      if (!surfaceRevealed()) return;
      handleHexTapped(q, r, hiveui::needsConfirm(layout));
      return;
    }
  }

  const fui::ActionEvent event = interactions.route(input);
  switch (event.action) {
    case hiveui::ActionMenuRow:
      switch (static_cast<hiveui::MenuRow>(event.value)) {
        case hiveui::MenuRow::Play:
          if (inProgress && !hive::over(game)) {
            thinking = false;
            clearSelection();
            goTo(hive::Screen::Board);
            return;
          }
          beginSoloGame();
          return;
        case hiveui::MenuRow::PlayNearby:
          enterLink(linkplay::GameId::Hive);
          return;
        case hiveui::MenuRow::HowToPlay:
          howToReturn = hive::Screen::Menu;
          howToPage = 0;
          goTo(hive::Screen::HowTo);
          return;
        case hiveui::MenuRow::Settings:
          settingsSelected = -1;
          goTo(hive::Screen::Settings);
          return;
        case hiveui::MenuRow::Count:
          return;
      }
      return;

    case hiveui::ActionSettingsRow:
      switch (static_cast<hiveui::SettingsRow>(event.value)) {
        case hiveui::SettingsRow::Opponent:
          opponent = (opponent == hive::Opponent::Computer) ? hive::Opponent::Human : hive::Opponent::Computer;
          inProgress = false;
          settingsSelected = static_cast<int>(hiveui::SettingsRow::Opponent);
          writeSave();
          requestUpdate();
          return;
        case hiveui::SettingsRow::Level:
          if (opponent != hive::Opponent::Computer) return;
          level = hive::nextLevel(level);
          inProgress = false;
          settingsSelected = static_cast<int>(hiveui::SettingsRow::Level);
          writeSave();
          requestUpdate();
          return;
        case hiveui::SettingsRow::PlayAs:
          if (opponent != hive::Opponent::Computer) return;
          playAs = hive::other(playAs);
          seat = playAs;
          inProgress = false;
          settingsSelected = static_cast<int>(hiveui::SettingsRow::PlayAs);
          writeSave();
          requestUpdate();
          return;
        case hiveui::SettingsRow::Count:
          return;
      }
      return;

    case hiveui::ActionHowTo:
      howToReturn = screen;
      howToPage = 0;
      goTo(hive::Screen::HowTo);
      return;

    case hiveui::ActionHowToPrev:
      if (howToPage > 0) {
        --howToPage;
        requestUpdate();
      }
      return;

    case hiveui::ActionHowToNext:
      if (howToPage + 1 < hiveui::kHowToPages) {
        ++howToPage;
        requestUpdate();
      } else {
        goTo(howToReturn);
      }
      return;

    case hiveui::ActionReserveBug: {
      if (!myMove() || thinking || hive::over(game)) return;
      const int bugIdx = static_cast<int>(event.value);
      if (bugIdx < 0 || bugIdx >= static_cast<int>(hive::Bug::Count)) return;
      const hive::Bug bug = static_cast<hive::Bug>(bugIdx);
      if (hive::mustPlaceQueen(game, game.toMove) && bug != hive::Bug::Queen) return;
      if (hive::reserveCount(game, game.toMove, bug) <= 0) return;

      hasAimed = false;
      hasInspected = false;
      if (selectedReserveBug == bugIdx) {
        clearSelection();
      } else {
        selectedReserveBug = bugIdx;
        selectedBoardPiece = hive::kNoPiece;
        legalDestCount = hive::generatePlacements(game, game.toMove, legalDests);
      }
      requestUpdate();
      return;
    }

    case hiveui::ActionPass:
      if (myMove() && !thinking && isForcedPass()) {
        commitMove(hive::Move::pass());
      }
      return;

    case hiveui::ActionPanLeft:
      panCol = clampPan(panCol - 1);
      requestUpdate();
      return;

    case hiveui::ActionPanRight:
      panCol = clampPan(panCol + 1);
      requestUpdate();
      return;

    case hiveui::ActionPanUp:
      panRow = clampPan(panRow - 1);
      requestUpdate();
      return;

    case hiveui::ActionPanDown:
      panRow = clampPan(panRow + 1);
      requestUpdate();
      return;

    case hiveui::ActionCenter:
      if (panCol != 0 || panRow != 0) {
        panCol = 0;
        panRow = 0;
        requestUpdate();
      }
      return;

    case hiveui::ActionAgain:
      if (inMatch()) {
        proposeRematch();
        return;
      }
      beginSoloGame();
      return;

    case hiveui::ActionDone:
      if (inMatch()) {
        leaveLink();
        return;
      }
      goTo(hive::Screen::Menu);
      return;

    default:
      return;
  }
}

void HiveActivity::gameRender() {
  namespace fui = freeink::ui;

  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer);
  const fui::DeviceContext device = target.deviceContext();
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, device, noInput, interactions);
  toybox::Screen surface(frame);

  switch (screen) {
    case hive::Screen::Menu: {
      hiveui::MenuModel model;
      model.selected = menuSelected;
      model.inProgress = inProgress && !hive::over(game);
      model.moveNumber = static_cast<int>(game.ply);
      model.hasHistory = hasHistory;
      model.lastResult = lastResult;
      model.wins = wins;
      model.losses = losses;
      model.draws = draws;
      if (model.inProgress) {
        model.ornamentPieces = game.pieces;
      } else if (hasHistory) {
        model.ornamentPieces = lastPieces;
      }
      hiveui::buildMenu(surface, model);
      break;
    }

    case hive::Screen::Settings: {
      hiveui::SettingsModel model;
      model.selected = settingsSelected;
      model.opponent = opponent;
      model.level = level;
      model.playAs = playAs;
      hiveui::buildSettings(surface, model);
      break;
    }

    case hive::Screen::Board: {
      hiveui::BoardModel model;
      model.game = game;
      model.seat = seat;
      model.sharedDevice = !inMatch() && opponent == hive::Opponent::Human;
      model.yourTurn = myMove();
      model.thinking = thinking;
      model.forcedPass = model.yourTurn && !thinking && isForcedPass();
      if (inMatch()) {
        model.opponentName = opponentName();
        player::shortName(opponentName(), theirShortName, sizeof(theirShortName));
        model.shortOpponent = theirShortName;
      }
      model.panCol = panCol;
      model.panRow = panRow;
      model.selectedReserveBug = selectedReserveBug;
      model.selectedBoardPiece = selectedBoardPiece;
      model.legalDestCount = legalDestCount;
      for (int i = 0; i < legalDestCount; ++i) model.legalDests[i] = legalDests[i];
      model.hasAimed = hasAimed;
      model.aimed = aimed;
      model.hasInspected = hasInspected;
      model.inspected = inspected;
      hiveui::buildBoard(surface, model);
      break;
    }

    case hive::Screen::Result: {
      hiveui::ResultModel model;
      model.game = game;
      model.seat = seat;
      model.sharedDevice = !inMatch() && opponent == hive::Opponent::Human;
      if (inMatch()) {
        player::shortName(opponentName(), theirShortName, sizeof(theirShortName));
        model.shortOpponent = theirShortName;
      }
      hiveui::buildResult(surface, model);
      break;
    }

    case hive::Screen::HowTo: {
      hiveui::HowToModel model;
      model.page = howToPage;
      model.fromGame = (howToReturn == hive::Screen::Board);
      hiveui::buildHowTo(surface, model);
      break;
    }
  }

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Hive");

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
