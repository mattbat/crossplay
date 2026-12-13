// Port of CrossPlay's built-in Weather app (forecast fetch, Open-Meteo JSON
// parser, C/F formatting, and offline SD cache) to a standalone SD-card
// WebAssembly module using CrossPlay's Host ABI v1 (`sdk/crossplay_sdk.h`).
//
// Exercises: opt-in `"network"` permission (`cp::net::http_get`), JSON parsing,
// SD cache persistence, battery/board diagnostics, and unit toggling.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "crossplay_sdk.h"

namespace {

constexpr char kForecastUrl[] =
    "https://api.open-meteo.com/v1/forecast?latitude=41.88&longitude=-87.63"
    "&current=temperature_2m,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min"
    "&forecast_days=5&timezone=auto";

struct ForecastSummary {
  bool valid = false;
  int32_t nowTenthsC = 0;
  int32_t nowCode = -1;
  int32_t highTenthsC = 0;
  int32_t lowTenthsC = 0;
  int32_t httpStatus = 0;
  int32_t lastError = 0;
};

ForecastSummary gForecast;
bool gFahrenheit = true;

// Minimal, allocation-free JSON number extractor for Open-Meteo responses.
bool extractNumberAfter(const char* json, const char* anchor, const char* key, double& out) {
  const char* base = anchor ? std::strstr(json, anchor) : json;
  if (!base) return false;
  const char* pos = std::strstr(base, key);
  if (!pos) return false;
  pos += std::strlen(key);
  while (*pos == ' ' || *pos == ':' || *pos == '[' || *pos == '\t') ++pos;
  char* end = nullptr;
  const double v = std::strtod(pos, &end);
  if (end == pos) return false;
  out = v;
  return true;
}

bool parseOpenMeteo(const char* json, ForecastSummary& out) {
  double nowC = 0, code = -1, hi = 0, lo = 0;
  if (!extractNumberAfter(json, "\"current\":", "\"temperature_2m\"", nowC)) return false;
  extractNumberAfter(json, "\"current\":", "\"weather_code\"", code);
  extractNumberAfter(json, "\"daily\":", "\"temperature_2m_max\"", hi);
  extractNumberAfter(json, "\"daily\":", "\"temperature_2m_min\"", lo);
  out.nowTenthsC = static_cast<int32_t>(nowC * 10.0 + (nowC >= 0 ? 0.5 : -0.5));
  out.nowCode = static_cast<int32_t>(code);
  out.highTenthsC = static_cast<int32_t>(hi * 10.0 + (hi >= 0 ? 0.5 : -0.5));
  out.lowTenthsC = static_cast<int32_t>(lo * 10.0 + (lo >= 0 ? 0.5 : -0.5));
  out.valid = true;
  return true;
}

const char* skyWords(int32_t wmoCode) {
  if (wmoCode == 0) return "CLEAR";
  if (wmoCode >= 1 && wmoCode <= 3) return "PARTLY CLOUDY";
  if (wmoCode == 45 || wmoCode == 48) return "FOG";
  if (wmoCode >= 51 && wmoCode <= 57) return "DRIZZLE";
  if ((wmoCode >= 61 && wmoCode <= 67) || (wmoCode >= 80 && wmoCode <= 82)) return "RAIN";
  if ((wmoCode >= 71 && wmoCode <= 77) || wmoCode == 85 || wmoCode == 86) return "SNOW";
  if (wmoCode >= 95) return "THUNDER";
  return "UNKNOWN";
}

int32_t toDisplayDeg(int32_t tenthsC, bool fahrenheit) {
  if (!fahrenheit) return (tenthsC + (tenthsC >= 0 ? 5 : -5)) / 10;
  const int32_t tenthsF = (tenthsC * 9) / 5 + 320;
  return (tenthsF + (tenthsF >= 0 ? 5 : -5)) / 10;
}

void saveCache() {
  if (!gForecast.valid) return;
  char buf[96];
  const int n = std::snprintf(buf, sizeof(buf), "%d %d %d %d %d\n", static_cast<int>(gForecast.nowTenthsC),
                              static_cast<int>(gForecast.nowCode), static_cast<int>(gForecast.highTenthsC),
                              static_cast<int>(gForecast.lowTenthsC), gFahrenheit ? 1 : 0);
  if (n > 0) cp::storage::write("cache.txt", buf, n);
}

void loadCache() {
  char buf[96] = {};
  const int32_t n = cp::storage::read("cache.txt", buf, sizeof(buf) - 1);
  if (n <= 0) return;
  buf[n] = '\0';
  int nowC = 0, code = -1, hi = 0, lo = 0, f = 1;
  if (std::sscanf(buf, "%d %d %d %d %d", &nowC, &code, &hi, &lo, &f) == 5) {
    gForecast.nowTenthsC = nowC;
    gForecast.nowCode = code;
    gForecast.highTenthsC = hi;
    gForecast.lowTenthsC = lo;
    gForecast.valid = true;
    gFahrenheit = (f != 0);
  }
}

void fetchForecast() {
  static char body[4096];
  int32_t status = 0;
  const int32_t n = cp::net::http_get(kForecastUrl, body, sizeof(body) - 1, status);
  gForecast.httpStatus = status;
  if (n <= 0) {
    gForecast.lastError = n;
    return;
  }
  body[n] = '\0';
  gForecast.lastError = 0;
  if (parseOpenMeteo(body, gForecast)) {
    saveCache();
  }
}

}  // namespace

extern "C" {

CP_EXPORT("app_enter") void app_enter() {
  gForecast = ForecastSummary{};
  loadCache();
  fetchForecast();
  cp::app::request_update();
}

CP_EXPORT("app_exit") void app_exit() { saveCache(); }
CP_EXPORT("app_sleep") void app_sleep() { saveCache(); }

CP_EXPORT("app_loop") void app_loop() {
  if (cp::input::released(cp::Button::Back)) {
    saveCache();
    cp::app::leave();
    return;
  }
  if (cp::input::released(cp::Button::Up) || cp::input::released(cp::Button::Down)) {
    gFahrenheit = !gFahrenheit;
    saveCache();
    cp::app::request_update();
    return;
  }
  cp::Touch t;
  const bool tapped = cp::input::poll_touch(t) && t.kind == cp::TouchKind::Tap;
  if (cp::input::released(cp::Button::Confirm) || tapped) {
    fetchForecast();
    cp::app::request_update();
  }
}

CP_EXPORT("app_render") void app_render() {
  const int32_t sw = cp::display::width();
  const int32_t sh = cp::display::height();
  cp::display::clear(false);
  cp::display::header("WEATHER");

  if (!gForecast.valid) {
    const char* msg = (gForecast.lastError == cp::kErrDenied) ? "NETWORK PERMISSION DENIED" : "NO FORECAST AVAILABLE";
    const int32_t mw = cp::display::measure_text(msg, cp::Font::Body);
    cp::display::text((sw - mw) / 2, sh / 2 - 20, msg, cp::Font::Body, true);
  } else {
    char degBuf[24];
    std::snprintf(degBuf, sizeof(degBuf), "%d%s", static_cast<int>(toDisplayDeg(gForecast.nowTenthsC, gFahrenheit)),
                  gFahrenheit ? "F" : "C");
    const int32_t dw = cp::display::measure_text(degBuf, cp::Font::Display);
    cp::display::text((sw - dw) / 2, 160, degBuf, cp::Font::Display, true);

    const char* sky = skyWords(gForecast.nowCode);
    const int32_t skW = cp::display::measure_text(sky, cp::Font::Heading);
    cp::display::text((sw - skW) / 2, 270, sky, cp::Font::Heading, true);

    char hilo[48];
    std::snprintf(hilo, sizeof(hilo), "HIGH %d  LOW %d",
                  static_cast<int>(toDisplayDeg(gForecast.highTenthsC, gFahrenheit)),
                  static_cast<int>(toDisplayDeg(gForecast.lowTenthsC, gFahrenheit)));
    const int32_t hlW = cp::display::measure_text(hilo, cp::Font::Body);
    cp::display::text((sw - hlW) / 2, 340, hilo, cp::Font::Body, true);
  }

  char meta[64];
  char board[24] = {};
  const int32_t bl = cp::device::board_name(board, sizeof(board) - 1);
  if (bl > 0) board[bl] = '\0';
  std::snprintf(meta, sizeof(meta), "BOARD: %s  BAT: %d%%", board[0] ? board : "?",
                static_cast<int>(cp::device::battery_pct()));
  cp::display::text(24, sh - 110, meta, cp::Font::Small, true);

  cp::display::button_hints("Back", "Refresh", "C/F");
  cp::display::flush(cp::Refresh::Fast);
}

// ---- Test exports ----

CP_EXPORT("cp_test_valid") int32_t cp_test_valid() { return gForecast.valid ? 1 : 0; }
CP_EXPORT("cp_test_now_tenths_c") int32_t cp_test_now_tenths_c() { return gForecast.nowTenthsC; }
CP_EXPORT("cp_test_wmo_code") int32_t cp_test_wmo_code() { return gForecast.nowCode; }
CP_EXPORT("cp_test_last_error") int32_t cp_test_last_error() { return gForecast.lastError; }
CP_EXPORT("cp_test_to_deg") int32_t cp_test_to_deg(int32_t tenthsC, int32_t fahr) {
  return toDisplayDeg(tenthsC, fahr != 0);
}

}  // extern "C"
