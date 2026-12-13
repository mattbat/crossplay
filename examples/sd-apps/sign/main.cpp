// Port of CrossPlay's built-in Sign app to a standalone SD-card WebAssembly
// module using CrossPlay's Host ABI v1 (`sdk/crossplay_sdk.h`).
//
// Exercises: live 4-way orientation switching (portrait / landscape / flipped),
// light/dark full-screen rendering, RTC epoch timestamp stamps, and SignCore
// state serialization to jailed SD storage.

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "SignCore.h"
#include "crossplay_sdk.h"

namespace {

sign::State gState;
bool gShowingSign = false;
int gSelectedPreset = 0;

void loadSignState() {
  char buf[512] = {};
  const int32_t n = cp::storage::read("sign.txt", buf, sizeof(buf) - 1);
  if (n > 0) {
    sign::decode(buf, static_cast<size_t>(n), gState);
  }
}

void saveSignState() {
  char buf[512];
  const size_t n = sign::encode(gState, buf, sizeof(buf));
  if (n > 0) {
    cp::storage::write("sign.txt", buf, static_cast<int32_t>(n));
  }
}

void showPreset(int idx) {
  if (idx < 0 || idx >= sign::PRESET_COUNT) return;
  sign::normalise(sign::PRESETS[idx].text, gState.current.text);
  gState.current.dark = sign::PRESETS[idx].dark;
  gState.current.setAt = cp::device::epoch();
  gShowingSign = true;
  cp::display::set_orientation(static_cast<cp::Orientation>(gState.turn));
  saveSignState();
  cp::app::request_update();
}

}  // namespace

extern "C" {

CP_EXPORT("app_enter") void app_enter() {
  gState = sign::State{};
  gShowingSign = false;
  gSelectedPreset = 0;
  loadSignState();
  cp::display::set_orientation(cp::Orientation::Portrait);
  cp::app::request_update();
}

CP_EXPORT("app_exit") void app_exit() {
  cp::display::set_orientation(cp::Orientation::Portrait);
  saveSignState();
}

CP_EXPORT("app_sleep") void app_sleep() { saveSignState(); }

CP_EXPORT("app_loop") void app_loop() {
  if (cp::input::released(cp::Button::Back)) {
    if (gShowingSign) {
      gShowingSign = false;
      cp::display::set_orientation(cp::Orientation::Portrait);
      cp::app::request_update();
      return;
    }
    saveSignState();
    cp::app::leave();
    return;
  }

  cp::Touch touch;
  const bool tapped = cp::input::poll_touch(touch) && touch.kind == cp::TouchKind::Tap;

  if (gShowingSign) {
    // Rotate through all 4 orientations on Up/Down or tap.
    if (cp::input::released(cp::Button::Confirm) || cp::input::released(cp::Button::Up) || tapped) {
      gState.turn = sign::nextTurn(gState.turn);
      cp::display::set_orientation(static_cast<cp::Orientation>(gState.turn));
      saveSignState();
      cp::app::request_update();
    }
    return;
  }

  if (cp::input::released(cp::Button::Up)) {
    gSelectedPreset = (gSelectedPreset + sign::PRESET_COUNT - 1) % sign::PRESET_COUNT;
    cp::app::request_update();
    return;
  }
  if (cp::input::released(cp::Button::Down)) {
    gSelectedPreset = (gSelectedPreset + 1) % sign::PRESET_COUNT;
    cp::app::request_update();
    return;
  }
  if (cp::input::released(cp::Button::Confirm)) {
    showPreset(gSelectedPreset);
    return;
  }
  if (tapped && touch.y >= 110) {
    const int idx = (touch.y - 110) / 88;
    if (idx >= 0 && idx < sign::PRESET_COUNT) {
      gSelectedPreset = idx;
      showPreset(idx);
    }
  }
}

CP_EXPORT("app_render") void app_render() {
  const int32_t sw = cp::display::width();
  const int32_t sh = cp::display::height();

  if (gShowingSign) {
    const bool dark = gState.current.dark;
    cp::display::clear(dark);
    if (!dark) {
      cp::display::rect(44, 44, sw - 88, sh - 88, true);
    }
    const int32_t tw = cp::display::measure_text(gState.current.text, cp::Font::Display);
    cp::display::text((sw - tw) / 2, sh / 2 - 20, gState.current.text, cp::Font::Display, !dark);

    if (gState.current.setAt > 0) {
      const int totalMin = static_cast<int>((gState.current.setAt / 60) % (24 * 60));
      char stamp[32];
      sign::formatStamp(totalMin / 60, totalMin % 60, false, stamp, sizeof(stamp));
      const int32_t stW = cp::display::measure_text(stamp, cp::Font::Small);
      const int32_t sx = sign::stampOnLeft(gState.turn) ? 56 : (sw - stW - 56);
      cp::display::text(sx, sh - 72, stamp, cp::Font::Small, !dark);
    }
    cp::display::flush(cp::Refresh::Full);
    return;
  }

  cp::display::clear(false);
  cp::display::header("SIGN");
  for (int i = 0; i < sign::PRESET_COUNT; ++i) {
    const int32_t y = 110 + i * 88;
    const bool sel = (i == gSelectedPreset);
    if (sel) {
      cp::display::fill_rect(28, y, sw - 56, 72, true);
    } else {
      cp::display::rect(28, y, sw - 56, 72, true);
    }
    cp::display::text(48, y + 24, sign::PRESETS[i].text, cp::Font::Heading, !sel);
  }
  const char* tLabel = sign::turnLabel(gState.turn);
  cp::display::text(28, sh - 120, tLabel, cp::Font::Small, true);
  cp::display::button_hints("Back", "Show", "Up", "Down");
  cp::display::flush(cp::Refresh::Fast);
}

// ---- Parity exports (verified against native SignCore.h) ----

CP_EXPORT("cp_test_next_turn") int32_t cp_test_next_turn(int32_t turn) { return sign::nextTurn(turn); }

CP_EXPORT("cp_test_default_back_at") int32_t cp_test_default_back_at(int32_t known, int32_t h, int32_t m) {
  return sign::defaultBackAt(known != 0, h, m);
}

CP_EXPORT("cp_test_roundtrip_state") int32_t cp_test_roundtrip_state(int32_t turn, int32_t dark) {
  sign::State src;
  src.turn = turn;
  sign::normalise("  in   a   meeting! ", src.current.text);
  src.current.dark = (dark != 0);
  src.current.setAt = 1797150000LL;
  sign::rememberCustom(src, "LUNCH");
  sign::rememberCustom(src, "WALKING DOG");
  char buf[512];
  const size_t n = sign::encode(src, buf, sizeof(buf));
  if (n == 0) return -1;
  sign::State dst;
  if (!sign::decode(buf, n, dst)) return -2;
  if (dst.turn != src.turn || dst.current.dark != src.current.dark || dst.current.setAt != src.current.setAt) {
    return -3;
  }
  if (std::strcmp(dst.current.text, "IN A MEETING!") != 0) return -4;
  if (std::strcmp(dst.recent[0], "WALKING DOG") != 0 || std::strcmp(dst.recent[1], "LUNCH") != 0) return -5;
  return 1;
}

CP_EXPORT("cp_test_turn") int32_t cp_test_turn() { return gState.turn; }
CP_EXPORT("cp_test_showing") int32_t cp_test_showing() { return gShowingSign ? 1 : 0; }

}  // extern "C"
