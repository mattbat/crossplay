#pragma once

// CrossPlay SD-Card WebAssembly App SDK (Host ABI v1)
//
// Header-only C++20 wrapper over the `env.cp_*` host imports provided by
// CrossPlay's SD-card WebAssembly loader (`src/apps_local/sdapps/`).
//
// Build a standalone app with WASI SDK / clang++ targeting wasm32:
//   clang++ --target=wasm32-wasi -mexec-model=reactor -Os -fno-exceptions \
//     -Ipath/to/sdk my_app.cpp -o app.wasm \
//     -Wl,--export=app_enter,--export=app_loop,--export=app_render,--export=app_sleep,--export=app_exit
//
// Then copy `manifest.json` + `app.wasm` into `/apps/<slug>/` on the SD card.

#include <cstddef>
#include <cstdint>
#include <cstring>

#if defined(__wasm__)
#define CP_IMPORT(name) __attribute__((import_module("env"), import_name(name)))
#define CP_EXPORT(name) __attribute__((export_name(name)))
#else
#define CP_IMPORT(name)
#define CP_EXPORT(name)
#endif

extern "C" {

// Display
CP_IMPORT("cp_display_width") int32_t cp_display_width();
CP_IMPORT("cp_display_height") int32_t cp_display_height();
CP_IMPORT("cp_display_set_orientation") void cp_display_set_orientation(int32_t orient);
CP_IMPORT("cp_display_clear") void cp_display_clear(int32_t color);
CP_IMPORT("cp_display_pixel") void cp_display_pixel(int32_t x, int32_t y, int32_t color);
CP_IMPORT("cp_display_line") void cp_display_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t color);
CP_IMPORT("cp_display_rect") void cp_display_rect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t color);
CP_IMPORT("cp_display_fill_rect") void cp_display_fill_rect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t color);
CP_IMPORT("cp_display_circle") void cp_display_circle(int32_t cx, int32_t cy, int32_t r, int32_t color);
CP_IMPORT("cp_display_fill_circle") void cp_display_fill_circle(int32_t cx, int32_t cy, int32_t r, int32_t color);
CP_IMPORT("cp_display_text")
int32_t cp_display_text(int32_t x, int32_t y, const char* text, int32_t len, int32_t font, int32_t color);
CP_IMPORT("cp_display_measure_text") int32_t cp_display_measure_text(const char* text, int32_t len, int32_t font);
CP_IMPORT("cp_display_header") void cp_display_header(const char* title, int32_t len);
CP_IMPORT("cp_display_button_hints")
void cp_display_button_hints(const char* b1, int32_t l1, const char* b2, int32_t l2, const char* b3, int32_t l3,
                             const char* b4, int32_t l4);
CP_IMPORT("cp_display_flush") void cp_display_flush(int32_t mode);

// Input
CP_IMPORT("cp_input_button_released") int32_t cp_input_button_released(int32_t btn);
CP_IMPORT("cp_input_button_pressed") int32_t cp_input_button_pressed(int32_t btn);
CP_IMPORT("cp_input_button_held") int32_t cp_input_button_held(int32_t btn);
CP_IMPORT("cp_input_poll_touch") int32_t cp_input_poll_touch(int32_t* out5);

// Jailed storage (`/apps/<slug>/data/`)
CP_IMPORT("cp_storage_read") int32_t cp_storage_read(const char* path, int32_t plen, void* out, int32_t cap);
CP_IMPORT("cp_storage_write") int32_t cp_storage_write(const char* path, int32_t plen, const void* data, int32_t len);
CP_IMPORT("cp_storage_exists") int32_t cp_storage_exists(const char* path, int32_t plen);
CP_IMPORT("cp_storage_delete") int32_t cp_storage_delete(const char* path, int32_t plen);

// Hardware & Time
CP_IMPORT("cp_time_millis") int32_t cp_time_millis();
CP_IMPORT("cp_time_epoch") int64_t cp_time_epoch();
CP_IMPORT("cp_device_battery_pct") int32_t cp_device_battery_pct();
CP_IMPORT("cp_device_beep") void cp_device_beep(int32_t freq_hz, int32_t duration_ms);
CP_IMPORT("cp_device_random_u32") int32_t cp_device_random_u32();
CP_IMPORT("cp_device_board_name") int32_t cp_device_board_name(char* out, int32_t cap);

// Opt-in network (requires `"network"` permission in manifest.json)
CP_IMPORT("cp_net_http_get")
int32_t cp_net_http_get(const char* url, int32_t ulen, void* out, int32_t cap, int32_t* out_status);

// Lifecycle & Logging
CP_IMPORT("cp_app_request_update") void cp_app_request_update();
CP_IMPORT("cp_app_leave") void cp_app_leave();
CP_IMPORT("cp_log") void cp_log(int32_t level, const char* msg, int32_t len);

}  // extern "C"

namespace cp {

constexpr int32_t kErrOk = 0;
constexpr int32_t kErrInvalid = -1;
constexpr int32_t kErrNotFound = -2;
constexpr int32_t kErrIo = -3;
constexpr int32_t kErrDenied = -4;
constexpr int32_t kErrNet = -5;
constexpr int32_t kErrTooLarge = -6;

enum class Orientation : int32_t { Portrait = 0, Landscape = 1, PortraitFlipped = 2, LandscapeFlipped = 3 };
enum class Font : int32_t { Small = 0, Body = 1, Heading = 2, Display = 3 };
enum class Refresh : int32_t { Fast = 0, Half = 1, Full = 2 };
enum class Button : int32_t { Back = 0, Confirm = 1, Up = 2, Down = 3, Left = 4, Right = 5 };
enum class TouchKind : int32_t { None = 0, Tap = 1, Hold = 2, Swipe = 3 };

struct Touch {
  TouchKind kind = TouchKind::None;
  int32_t x = 0;
  int32_t y = 0;
  int32_t dx = 0;
  int32_t dy = 0;
};

namespace display {
inline int32_t width() { return cp_display_width(); }
inline int32_t height() { return cp_display_height(); }
inline void set_orientation(Orientation o) { cp_display_set_orientation(static_cast<int32_t>(o)); }
inline void clear(bool black = false) { cp_display_clear(black ? 1 : 0); }
inline void pixel(int32_t x, int32_t y, bool black = true) { cp_display_pixel(x, y, black ? 1 : 0); }
inline void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, bool black = true) {
  cp_display_line(x0, y0, x1, y1, black ? 1 : 0);
}
inline void rect(int32_t x, int32_t y, int32_t w, int32_t h, bool black = true) {
  cp_display_rect(x, y, w, h, black ? 1 : 0);
}
inline void fill_rect(int32_t x, int32_t y, int32_t w, int32_t h, bool black = true) {
  cp_display_fill_rect(x, y, w, h, black ? 1 : 0);
}
inline void circle(int32_t cx, int32_t cy, int32_t r, bool black = true) {
  cp_display_circle(cx, cy, r, black ? 1 : 0);
}
inline void fill_circle(int32_t cx, int32_t cy, int32_t r, bool black = true) {
  cp_display_fill_circle(cx, cy, r, black ? 1 : 0);
}
inline int32_t text(int32_t x, int32_t y, const char* s, Font font = Font::Body, bool black = true) {
  return cp_display_text(x, y, s, static_cast<int32_t>(std::strlen(s)), static_cast<int32_t>(font), black ? 1 : 0);
}
inline int32_t measure_text(const char* s, Font font = Font::Body) {
  return cp_display_measure_text(s, static_cast<int32_t>(std::strlen(s)), static_cast<int32_t>(font));
}
inline void header(const char* title) { cp_display_header(title, static_cast<int32_t>(std::strlen(title))); }
inline void button_hints(const char* b1, const char* b2 = "", const char* b3 = "", const char* b4 = "") {
  cp_display_button_hints(b1, static_cast<int32_t>(std::strlen(b1)), b2, static_cast<int32_t>(std::strlen(b2)), b3,
                          static_cast<int32_t>(std::strlen(b3)), b4, static_cast<int32_t>(std::strlen(b4)));
}
inline void flush(Refresh mode = Refresh::Fast) { cp_display_flush(static_cast<int32_t>(mode)); }
}  // namespace display

namespace input {
inline bool released(Button b) { return cp_input_button_released(static_cast<int32_t>(b)) != 0; }
inline bool pressed(Button b) { return cp_input_button_pressed(static_cast<int32_t>(b)) != 0; }
inline bool held(Button b) { return cp_input_button_held(static_cast<int32_t>(b)) != 0; }
inline bool poll_touch(Touch& out) {
  int32_t raw[5] = {};
  if (cp_input_poll_touch(raw) == 0) return false;
  out.kind = static_cast<TouchKind>(raw[0]);
  out.x = raw[1];
  out.y = raw[2];
  out.dx = raw[3];
  out.dy = raw[4];
  return true;
}
}  // namespace input

namespace storage {
inline int32_t read(const char* relPath, void* out, int32_t cap) {
  return cp_storage_read(relPath, static_cast<int32_t>(std::strlen(relPath)), out, cap);
}
inline int32_t write(const char* relPath, const void* data, int32_t len) {
  return cp_storage_write(relPath, static_cast<int32_t>(std::strlen(relPath)), data, len);
}
inline bool exists(const char* relPath) {
  return cp_storage_exists(relPath, static_cast<int32_t>(std::strlen(relPath))) > 0;
}
inline bool remove(const char* relPath) {
  return cp_storage_delete(relPath, static_cast<int32_t>(std::strlen(relPath))) > 0;
}
}  // namespace storage

namespace device {
inline uint32_t millis() { return static_cast<uint32_t>(cp_time_millis()); }
inline int64_t epoch() { return cp_time_epoch(); }
inline int32_t battery_pct() { return cp_device_battery_pct(); }
inline void beep(uint32_t freqHz, uint32_t durationMs = 0) {
  cp_device_beep(static_cast<int32_t>(freqHz), static_cast<int32_t>(durationMs));
}
inline uint32_t random_u32() { return static_cast<uint32_t>(cp_device_random_u32()); }
inline int32_t board_name(char* out, int32_t cap) { return cp_device_board_name(out, cap); }
}  // namespace device

namespace net {
inline int32_t http_get(const char* url, void* out, int32_t cap, int32_t& status) {
  return cp_net_http_get(url, static_cast<int32_t>(std::strlen(url)), out, cap, &status);
}
}  // namespace net

namespace app {
inline void request_update() { cp_app_request_update(); }
inline void leave() { cp_app_leave(); }
inline void log_info(const char* msg) { cp_log(1, msg, static_cast<int32_t>(std::strlen(msg))); }
inline void log_err(const char* msg) { cp_log(2, msg, static_cast<int32_t>(std::strlen(msg))); }
}  // namespace app

}  // namespace cp
