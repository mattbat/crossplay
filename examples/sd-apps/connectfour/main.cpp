// Port of CrossPlay's built-in Connect Four game to a standalone SD-card
// WebAssembly module using CrossPlay's Host ABI v1 (`sdk/crossplay_sdk.h`).
//
// Exercises: 2D board & disc graphics, touch column selection + physical button
// navigation, CPU-intensive 7-ply alpha-beta minimax AI (ConnectFourBrain.h),
// and SD-persisted W/L/D history.

#include <cstdint>
#include <cstdio>

#include "ConnectFourBrain.h"
#include "ConnectFourCore.h"
#include "crossplay_sdk.h"

namespace {

connectfour::Game gGame;
int gCursorCol = 3;
int gWins = 0;
int gLosses = 0;
int gDraws = 0;
bool gRecordedOutcome = false;

void loadStats() {
  char buf[64] = {};
  const int32_t n = cp::storage::read("stats.txt", buf, sizeof(buf) - 1);
  if (n <= 0) return;
  buf[n] = '\0';
  int w = 0, l = 0, d = 0;
  if (std::sscanf(buf, "%d %d %d", &w, &l, &d) == 3) {
    gWins = w;
    gLosses = l;
    gDraws = d;
  }
}

void saveStats() {
  char buf[64];
  const int n = std::snprintf(buf, sizeof(buf), "%d %d %d\n", gWins, gLosses, gDraws);
  if (n > 0) cp::storage::write("stats.txt", buf, n);
}

void recordIfFinished() {
  if (gRecordedOutcome || !connectfour::over(gGame)) return;
  gRecordedOutcome = true;
  if (gGame.outcome == connectfour::Outcome::LightWins) {
    ++gWins;
  } else if (gGame.outcome == connectfour::Outcome::DarkWins) {
    ++gLosses;
  } else {
    ++gDraws;
  }
  saveStats();
}

void playHumanMove(int col) {
  if (!connectfour::drop(gGame, col)) return;
  recordIfFinished();
  if (!connectfour::over(gGame) && gGame.turn == connectfour::kDark) {
    const int aiCol = connectfour::chooseColumn(gGame);
    if (aiCol != connectfour::kNoColumn) {
      connectfour::drop(gGame, aiCol);
      recordIfFinished();
    }
  }
  cp::app::request_update();
}

}  // namespace

extern "C" {

CP_EXPORT("app_enter") void app_enter() {
  connectfour::start(gGame);
  gCursorCol = 3;
  gRecordedOutcome = false;
  loadStats();
  cp::app::request_update();
}

CP_EXPORT("app_exit") void app_exit() { saveStats(); }
CP_EXPORT("app_sleep") void app_sleep() { saveStats(); }

CP_EXPORT("app_loop") void app_loop() {
  if (cp::input::released(cp::Button::Back)) {
    saveStats();
    cp::app::leave();
    return;
  }

  if (connectfour::over(gGame)) {
    cp::Touch t;
    const bool tapped = cp::input::poll_touch(t) && t.kind == cp::TouchKind::Tap;
    if (cp::input::released(cp::Button::Confirm) || tapped) {
      connectfour::start(gGame);
      gCursorCol = 3;
      gRecordedOutcome = false;
      cp::app::request_update();
    }
    return;
  }

  if (cp::input::released(cp::Button::Left) || cp::input::released(cp::Button::Up)) {
    gCursorCol = (gCursorCol + connectfour::kColumns - 1) % connectfour::kColumns;
    cp::app::request_update();
    return;
  }
  if (cp::input::released(cp::Button::Right) || cp::input::released(cp::Button::Down)) {
    gCursorCol = (gCursorCol + 1) % connectfour::kColumns;
    cp::app::request_update();
    return;
  }
  if (cp::input::released(cp::Button::Confirm)) {
    playHumanMove(gCursorCol);
    return;
  }

  cp::Touch touch;
  if (cp::input::poll_touch(touch) && touch.kind == cp::TouchKind::Tap) {
    const int32_t sw = cp::display::width();
    const int32_t margin = 20;
    const int32_t cell = (sw - margin * 2) / connectfour::kColumns;
    const int col = (touch.x - margin) / cell;
    if (col >= 0 && col < connectfour::kColumns) {
      gCursorCol = col;
      playHumanMove(col);
    }
  }
}

CP_EXPORT("app_render") void app_render() {
  const int32_t sw = cp::display::width();
  const int32_t sh = cp::display::height();
  cp::display::clear(false);
  cp::display::header("CONNECT FOUR");

  const int32_t margin = 20;
  const int32_t cell = (sw - margin * 2) / connectfour::kColumns;
  const int32_t boardW = cell * connectfour::kColumns;
  const int32_t boardH = cell * connectfour::kRows;
  const int32_t boardX = (sw - boardW) / 2;
  const int32_t boardY = 140;

  // Column selector marker above board
  if (!connectfour::over(gGame)) {
    const int32_t selX = boardX + gCursorCol * cell + cell / 2;
    cp::display::fill_circle(selX, boardY - 22, 8, true);
  }

  cp::display::rect(boardX, boardY, boardW, boardH, true);
  const int32_t r = cell / 2 - 6;

  for (int col = 0; col < connectfour::kColumns; ++col) {
    for (int row = 0; row < connectfour::kRows; ++row) {
      // Row 0 is bottom in ConnectFourCore.h
      const int32_t drawRow = (connectfour::kRows - 1) - row;
      const int32_t cx = boardX + col * cell + cell / 2;
      const int32_t cy = boardY + drawRow * cell + cell / 2;
      const uint8_t v = gGame.cell[col][row];
      if (v == connectfour::kDark) {
        cp::display::fill_circle(cx, cy, r, true);
      } else if (v == connectfour::kLight) {
        cp::display::circle(cx, cy, r, true);
        cp::display::circle(cx, cy, r - 2, true);
      } else {
        cp::display::circle(cx, cy, 3, true);
      }
      if (col == gGame.lastColumn && row == gGame.lastRow) {
        cp::display::fill_circle(cx, cy, 4, v != connectfour::kDark);
      }
    }
  }

  const char* status = "YOUR TURN";
  if (gGame.outcome == connectfour::Outcome::LightWins) status = "YOU WIN!";
  if (gGame.outcome == connectfour::Outcome::DarkWins) status = "COMPUTER WINS";
  if (gGame.outcome == connectfour::Outcome::Draw) status = "DRAW";
  const int32_t stW = cp::display::measure_text(status, cp::Font::Heading);
  cp::display::text((sw - stW) / 2, boardY + boardH + 28, status, cp::Font::Heading, true);

  char scoreBuf[48];
  std::snprintf(scoreBuf, sizeof(scoreBuf), "W %d  L %d  D %d", gWins, gLosses, gDraws);
  const int32_t scW = cp::display::measure_text(scoreBuf, cp::Font::Small);
  cp::display::text((sw - scW) / 2, sh - 110, scoreBuf, cp::Font::Small, true);

  cp::display::button_hints("Back", connectfour::over(gGame) ? "New Game" : "Drop");
  cp::display::flush(cp::Refresh::Fast);
}

// ---- Parity & CPU benchmark exports (verified against native ConnectFourBrain.h) ----

CP_EXPORT("cp_test_reset") void cp_test_reset() {
  connectfour::start(gGame);
  gRecordedOutcome = false;
}

CP_EXPORT("cp_test_drop") int32_t cp_test_drop(int32_t col) { return connectfour::drop(gGame, col) ? 1 : 0; }

CP_EXPORT("cp_test_choose_col") int32_t cp_test_choose_col() { return connectfour::chooseColumn(gGame); }

CP_EXPORT("cp_test_outcome") int32_t cp_test_outcome() { return static_cast<int32_t>(gGame.outcome); }

CP_EXPORT("cp_test_disc_count") int32_t cp_test_disc_count() { return connectfour::discCount(gGame); }

CP_EXPORT("cp_test_evaluate") int32_t cp_test_evaluate(int32_t side) {
  return connectfour::evaluate(gGame, static_cast<uint8_t>(side));
}

}  // extern "C"
