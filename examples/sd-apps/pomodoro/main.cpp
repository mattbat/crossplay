// Port of CrossPlay's built-in Pomodoro app to a standalone SD-card WebAssembly
// module using CrossPlay's Host ABI v1 (`sdk/crossplay_sdk.h`).
//
// Exercises: millisecond timers, e-ink 5s repaint throttling, buzzer alarm
// tones, touch + button controls, custom digit entry, and jailed SD persistence.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "PomodoroCore.h"
#include "crossplay_sdk.h"

namespace {

enum class Mode : uint8_t { Setup, Running, Alarm };

Mode gMode = Mode::Setup;
uint32_t gSelectedSec = pomodoro::DEFAULT_SECONDS;
pomodoro::Timer gTimer;
pomodoro::Entry gEntry;
uint32_t gLastShownSec = 0;
uint32_t gAlarmStartedMs = 0;
uint32_t gLastToneHz = 0;
uint32_t gCompletedCount = 0;
int gPresetIdx = 1;  // 0=15m, 1=25m, 2=45m

constexpr uint32_t kPresets[] = {15U * 60U, 25U * 60U, 45U * 60U};
constexpr int kPresetCount = 3;
constexpr uint32_t kRingSegments = 12;

void saveState() {
  char buf[64];
  const int n = std::snprintf(buf, sizeof(buf), "%lu %lu\n", static_cast<unsigned long>(gSelectedSec),
                              static_cast<unsigned long>(gCompletedCount));
  if (n > 0) {
    cp::storage::write("state.txt", buf, n);
  }
}

void loadState() {
  char buf[64] = {};
  const int32_t n = cp::storage::read("state.txt", buf, sizeof(buf) - 1);
  if (n <= 0) return;
  buf[n] = '\0';
  unsigned long sec = 0;
  unsigned long done = 0;
  if (std::sscanf(buf, "%lu %lu", &sec, &done) == 2 && sec > 0 && sec <= pomodoro::MAX_SECONDS) {
    gSelectedSec = static_cast<uint32_t>(sec);
    gCompletedCount = static_cast<uint32_t>(done);
  }
}

void setTone(uint32_t hz) {
  if (hz == gLastToneHz) return;
  gLastToneHz = hz;
  cp::device::beep(hz, 0);
}

void startSession(uint32_t nowMs) {
  gTimer.start(gSelectedSec, nowMs);
  gLastShownSec = gTimer.shownSeconds(nowMs);
  gMode = Mode::Running;
  setTone(0);
  cp::app::request_update();
}

void drawRing(int32_t cx, int32_t cy, int32_t radius, uint32_t litSegments) {
  // 12-segment indicator around the countdown ring using Host ABI primitives.
  constexpr float kTwoPi = 6.2831853f;
  for (uint32_t i = 0; i < kRingSegments; ++i) {
    const float angle = (static_cast<float>(i) / static_cast<float>(kRingSegments)) * kTwoPi - 1.5707963f;
    const int32_t sx = cx + static_cast<int32_t>(std::lroundf(std::cosf(angle) * static_cast<float>(radius)));
    const int32_t sy = cy + static_cast<int32_t>(std::lroundf(std::sinf(angle) * static_cast<float>(radius)));
    if (i < litSegments) {
      cp::display::fill_circle(sx, sy, 14, true);
    } else {
      cp::display::circle(sx, sy, 14, true);
    }
  }
}

}  // namespace

extern "C" {

CP_EXPORT("app_enter") void app_enter() {
  gMode = Mode::Setup;
  gSelectedSec = pomodoro::DEFAULT_SECONDS;
  gCompletedCount = 0;
  gLastToneHz = 0;
  loadState();
  gEntry.setSeconds(gSelectedSec);
  cp::app::request_update();
}

CP_EXPORT("app_exit") void app_exit() {
  setTone(0);
  saveState();
}

CP_EXPORT("app_sleep") void app_sleep() {
  setTone(0);
  saveState();
}

CP_EXPORT("app_loop") void app_loop() {
  const uint32_t nowMs = cp::device::millis();

  if (cp::input::released(cp::Button::Back)) {
    if (gMode == Mode::Setup) {
      setTone(0);
      saveState();
      cp::app::leave();
      return;
    }
    setTone(0);
    gMode = Mode::Setup;
    cp::app::request_update();
    return;
  }

  cp::Touch touch;
  const bool tapped = cp::input::poll_touch(touch) && touch.kind == cp::TouchKind::Tap;

  if (gMode == Mode::Setup) {
    if (cp::input::released(cp::Button::Up)) {
      gPresetIdx = (gPresetIdx + kPresetCount - 1) % kPresetCount;
      gSelectedSec = kPresets[gPresetIdx];
      cp::app::request_update();
      return;
    }
    if (cp::input::released(cp::Button::Down)) {
      gPresetIdx = (gPresetIdx + 1) % kPresetCount;
      gSelectedSec = kPresets[gPresetIdx];
      cp::app::request_update();
      return;
    }
    if (cp::input::released(cp::Button::Confirm) || (tapped && touch.y > cp::display::height() - 180)) {
      startSession(nowMs);
      return;
    }
    if (tapped && touch.y >= 240 && touch.y < 510) {
      const int idx = (touch.y - 240) / 90;
      if (idx >= 0 && idx < kPresetCount) {
        gPresetIdx = idx;
        gSelectedSec = kPresets[idx];
        cp::app::request_update();
      }
    }
    return;
  }

  if (gMode == Mode::Running) {
    if (cp::input::released(cp::Button::Confirm) || tapped) {
      if (gTimer.running) {
        gTimer.pause(nowMs);
      } else {
        gTimer.resume(nowMs);
      }
      cp::app::request_update();
      return;
    }
    if (gTimer.finished(nowMs)) {
      gMode = Mode::Alarm;
      gAlarmStartedMs = nowMs;
      ++gCompletedCount;
      saveState();
      setTone(pomodoro::alarmToneHz(0));
      cp::app::request_update();
      return;
    }
    const uint32_t shown = gTimer.shownSeconds(nowMs);
    if (shown != gLastShownSec) {
      gLastShownSec = shown;
      cp::app::request_update();
    }
    return;
  }

  if (gMode == Mode::Alarm) {
    if (cp::input::released(cp::Button::Confirm) || tapped) {
      setTone(0);
      gMode = Mode::Setup;
      cp::app::request_update();
      return;
    }
    setTone(pomodoro::alarmToneHz(nowMs - gAlarmStartedMs));
  }
}

CP_EXPORT("app_render") void app_render() {
  const int32_t sw = cp::display::width();
  const int32_t sh = cp::display::height();
  cp::display::clear(false);
  cp::display::header("POMODORO");

  char clockBuf[24];
  if (gMode == Mode::Setup) {
    pomodoro::formatClock(clockBuf, sizeof(clockBuf), gSelectedSec);
    const int32_t tw = cp::display::measure_text(clockBuf, cp::Font::Display);
    cp::display::text((sw - tw) / 2, 110, clockBuf, cp::Font::Display, true);

    static const char* kLabels[] = {"15 MIN", "25 MIN", "45 MIN"};
    for (int i = 0; i < kPresetCount; ++i) {
      const int32_t y = 240 + i * 90;
      const bool sel = (gSelectedSec == kPresets[i]);
      if (sel) {
        cp::display::fill_rect(32, y, sw - 64, 72, true);
      } else {
        cp::display::rect(32, y, sw - 64, 72, true);
      }
      cp::display::text(56, y + 24, kLabels[i], cp::Font::Heading, !sel);
    }

    char doneBuf[32];
    std::snprintf(doneBuf, sizeof(doneBuf), "COMPLETED: %lu", static_cast<unsigned long>(gCompletedCount));
    cp::display::text(32, sh - 210, doneBuf, cp::Font::Small, true);

    cp::display::fill_rect(32, sh - 160, sw - 64, 92, true);
    const int32_t swStart = cp::display::measure_text("START", cp::Font::Heading);
    cp::display::text((sw - swStart) / 2, sh - 126, "START", cp::Font::Heading, false);
    cp::display::button_hints("Back", "Start", "Up", "Down");
  } else if (gMode == Mode::Running) {
    const uint32_t nowMs = cp::device::millis();
    const uint32_t shown = gTimer.shownSeconds(nowMs);
    const uint32_t totalSec = (gTimer.totalMs + 999U) / 1000U;
    const uint32_t lit = pomodoro::ringSegmentsLeft(shown, totalSec, kRingSegments);
    drawRing(sw / 2, sh / 2 - 20, 160, lit);

    pomodoro::formatClock(clockBuf, sizeof(clockBuf), shown);
    const int32_t tw = cp::display::measure_text(clockBuf, cp::Font::Display);
    cp::display::text((sw - tw) / 2, sh / 2 - 42, clockBuf, cp::Font::Display, true);

    const char* status = gTimer.running ? "FOCUS" : "PAUSED";
    const int32_t sws = cp::display::measure_text(status, cp::Font::Heading);
    cp::display::text((sw - sws) / 2, sh / 2 + 16, status, cp::Font::Heading, true);
    cp::display::button_hints("Stop", gTimer.running ? "Pause" : "Resume");
  } else {
    const int32_t tw = cp::display::measure_text("DONE!", cp::Font::Display);
    cp::display::text((sw - tw) / 2, sh / 2 - 40, "DONE!", cp::Font::Display, true);
    cp::display::button_hints("Back", "Dismiss");
  }

  cp::display::flush(cp::Refresh::Fast);
}

// ---- Parity & test exports (verified directly against native PomodoroCore.h) ----

CP_EXPORT("cp_test_display_seconds") int32_t cp_test_display_seconds(int32_t remainingMs) {
  return static_cast<int32_t>(pomodoro::displaySeconds(static_cast<uint32_t>(remainingMs)));
}

CP_EXPORT("cp_test_ring_segments") int32_t cp_test_ring_segments(int32_t leftSec, int32_t totalSec, int32_t segs) {
  return static_cast<int32_t>(pomodoro::ringSegmentsLeft(static_cast<uint32_t>(leftSec),
                                                         static_cast<uint32_t>(totalSec), static_cast<uint32_t>(segs)));
}

CP_EXPORT("cp_test_alarm_hz") int32_t cp_test_alarm_hz(int32_t elapsedMs) {
  return static_cast<int32_t>(pomodoro::alarmToneHz(static_cast<uint32_t>(elapsedMs)));
}

CP_EXPORT("cp_test_entry_digits") int32_t cp_test_entry_digits(int32_t field, int32_t d1, int32_t d2) {
  pomodoro::Entry e;
  e.select(static_cast<pomodoro::Field>(field));
  e.digit(static_cast<uint8_t>(d1));
  if (d2 >= 0) e.digit(static_cast<uint8_t>(d2));
  return static_cast<int32_t>(e.seconds());
}

CP_EXPORT("cp_test_mode") int32_t cp_test_mode() { return static_cast<int32_t>(gMode); }
CP_EXPORT("cp_test_completed") int32_t cp_test_completed() { return static_cast<int32_t>(gCompletedCount); }

}  // extern "C"
