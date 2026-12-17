#pragma once

// Versioned Host ABI v1 for SD-card WebAssembly apps.
//
// Both the real firmware backend (CrossPlayHostBackend) and the in-memory host
// test backend (MockHostBackend) implement `HostBackend`. WasmRuntime maps
// every `env.cp_*` WebAssembly import onto this interface and enforces manifest
// permissions and path sandboxing before delegating.

#include <cstddef>
#include <cstdint>

#include "SdAppManifest.h"

namespace sdapps {

constexpr int32_t kErrOk = 0;
constexpr int32_t kErrInvalid = -1;
constexpr int32_t kErrNotFound = -2;
constexpr int32_t kErrIo = -3;
constexpr int32_t kErrDenied = -4;
constexpr int32_t kErrNet = -5;
constexpr int32_t kErrTooLarge = -6;

enum class FontRole : int32_t {
  Small = 0,
  Body = 1,
  Heading = 2,
  Display = 3,
};

enum class RefreshMode : int32_t {
  Fast = 0,
  Half = 1,
  Full = 2,
};

enum class ButtonId : int32_t {
  Back = 0,
  Confirm = 1,
  Up = 2,
  Down = 3,
  Left = 4,
  Right = 5,
};

enum class TouchType : int32_t {
  None = 0,
  Tap = 1,
  Hold = 2,
  Swipe = 3,
};

struct TouchEvent {
  int32_t type = 0;  // TouchType
  int32_t x = 0;
  int32_t y = 0;
  int32_t dx = 0;
  int32_t dy = 0;
};

class HostBackend {
 public:
  virtual ~HostBackend() = default;

  // --- Display & UI ---
  virtual int32_t displayWidth() = 0;
  virtual int32_t displayHeight() = 0;
  virtual void displaySetOrientation(Orientation orient) = 0;
  virtual void displayClear(bool black) = 0;
  virtual void displayPixel(int32_t x, int32_t y, bool black) = 0;
  virtual void displayLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, bool black) = 0;
  virtual void displayRect(int32_t x, int32_t y, int32_t w, int32_t h, bool black) = 0;
  virtual void displayFillRect(int32_t x, int32_t y, int32_t w, int32_t h, bool black) = 0;
  virtual void displayCircle(int32_t cx, int32_t cy, int32_t r, bool black) = 0;
  virtual void displayFillCircle(int32_t cx, int32_t cy, int32_t r, bool black) = 0;
  virtual int32_t displayText(int32_t x, int32_t y, const char* text, FontRole font, bool black) = 0;
  virtual int32_t displayMeasureText(const char* text, FontRole font) = 0;
  virtual void displayHeader(const char* title) = 0;
  virtual void displayButtonHints(const char* b1, const char* b2, const char* b3, const char* b4) = 0;
  virtual void displayFlush(RefreshMode mode) = 0;

  // --- Input ---
  virtual bool inputButtonReleased(ButtonId btn) = 0;
  virtual bool inputButtonPressed(ButtonId btn) = 0;
  virtual bool inputButtonHeld(ButtonId btn) = 0;
  virtual bool inputPollTouch(TouchEvent& out) = 0;

  // --- Jailed Storage (already resolved to `<appsRoot>/<slug>/data/<rel>`) ---
  virtual int32_t storageRead(const char* fullPath, uint8_t* out, size_t cap) = 0;
  virtual int32_t storageWrite(const char* fullPath, const uint8_t* data, size_t len) = 0;
  virtual bool storageExists(const char* fullPath) = 0;
  virtual bool storageDelete(const char* fullPath) = 0;

  // --- Hardware & Time ---
  virtual uint32_t timeMillis() = 0;
  virtual int64_t timeEpoch() = 0;
  virtual int32_t batteryPct() = 0;
  virtual void beep(uint32_t freqHz, uint32_t durationMs) = 0;
  virtual uint32_t randomU32() = 0;
  virtual const char* boardName() = 0;

  // --- Network (only called when manifest declares "network") ---
  virtual int32_t httpGet(const char* url, uint8_t* out, size_t cap, int32_t& outStatus) = 0;

  // --- Lifecycle & Diagnostics ---
  virtual void requestUpdate() = 0;
  virtual void leave() = 0;
  virtual void log(int32_t level, const char* msg) = 0;
};

}  // namespace sdapps
