#pragma once

// In-memory HostBackend for host-tests/sdapps. Captures every display,
// orientation, input, buzzer, storage, and HTTP call so tests can assert exact
// behavior without hardware or an SD card.

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "SdAppHostApi.h"

namespace sdapps {

class MockHostBackend final : public HostBackend {
 public:
  int32_t width = 480;
  int32_t height = 800;
  Orientation orientation = Orientation::Portrait;
  uint32_t nowMs = 1000;
  int64_t epochSec = 1797150000LL;
  int32_t battery = 87;
  uint32_t rng = 0x12345678u;
  std::string board = "sticky";

  // Mocked inputs (consumed when polled)
  bool btnReleased[6] = {};
  bool btnPressed[6] = {};
  bool btnHeld[6] = {};
  bool hasTouch = false;
  TouchEvent pendingTouch{};

  // Mocked storage & HTTP
  std::map<std::string, std::vector<uint8_t>> files;
  std::map<std::string, std::string> httpResponses;
  int32_t nextHttpStatus = 200;
  bool failHttp = false;

  // Captured telemetry
  int clearCount = 0;
  bool lastClearBlack = false;
  int flushCount = 0;
  RefreshMode lastFlushMode = RefreshMode::Fast;
  int drawOps = 0;
  int updateRequests = 0;
  int leaveCount = 0;
  int httpCalls = 0;
  std::string lastHeader;
  std::vector<std::string> drawnTexts;
  std::vector<Orientation> orientationHistory;
  std::vector<uint32_t> beepFreqs;
  std::vector<std::string> logs;

  void resetFrameTelemetry() {
    clearCount = 0;
    flushCount = 0;
    drawOps = 0;
    drawnTexts.clear();
  }

  void clearInputs() {
    std::memset(btnReleased, 0, sizeof(btnReleased));
    std::memset(btnPressed, 0, sizeof(btnPressed));
    std::memset(btnHeld, 0, sizeof(btnHeld));
    hasTouch = false;
  }

  // Display
  int32_t displayWidth() override {
    return (orientation == Orientation::Landscape || orientation == Orientation::LandscapeFlipped) ? height : width;
  }
  int32_t displayHeight() override {
    return (orientation == Orientation::Landscape || orientation == Orientation::LandscapeFlipped) ? width : height;
  }
  void displaySetOrientation(Orientation orient) override {
    orientation = orient;
    orientationHistory.push_back(orient);
  }
  void displayClear(bool black) override {
    ++clearCount;
    lastClearBlack = black;
  }
  void displayPixel(int32_t, int32_t, bool) override { ++drawOps; }
  void displayLine(int32_t, int32_t, int32_t, int32_t, bool) override { ++drawOps; }
  void displayRect(int32_t, int32_t, int32_t, int32_t, bool) override { ++drawOps; }
  void displayFillRect(int32_t, int32_t, int32_t, int32_t, bool) override { ++drawOps; }
  void displayCircle(int32_t, int32_t, int32_t, bool) override { ++drawOps; }
  void displayFillCircle(int32_t, int32_t, int32_t, bool) override { ++drawOps; }
  int32_t displayText(int32_t, int32_t, const char* text, FontRole font, bool) override {
    ++drawOps;
    drawnTexts.emplace_back(text);
    return displayMeasureText(text, font);
  }
  int32_t displayMeasureText(const char* text, FontRole font) override {
    const int charW = font == FontRole::Display ? 22 : font == FontRole::Heading ? 12 : font == FontRole::Body ? 9 : 7;
    return static_cast<int32_t>(std::strlen(text)) * charW;
  }
  void displayHeader(const char* title) override {
    ++drawOps;
    lastHeader = title;
  }
  void displayButtonHints(const char*, const char*, const char*, const char*) override { ++drawOps; }
  void displayFlush(RefreshMode mode) override {
    ++flushCount;
    lastFlushMode = mode;
  }

  // Input
  bool inputButtonReleased(ButtonId btn) override { return btnReleased[static_cast<int>(btn)]; }
  bool inputButtonPressed(ButtonId btn) override { return btnPressed[static_cast<int>(btn)]; }
  bool inputButtonHeld(ButtonId btn) override { return btnHeld[static_cast<int>(btn)]; }
  bool inputPollTouch(TouchEvent& out) override {
    if (!hasTouch) return false;
    out = pendingTouch;
    hasTouch = false;
    return true;
  }

  // Storage
  int32_t storageRead(const char* fullPath, uint8_t* out, size_t cap) override {
    auto it = files.find(fullPath);
    if (it == files.end()) return kErrNotFound;
    const size_t n = std::min(it->second.size(), cap);
    if (n > 0) std::memcpy(out, it->second.data(), n);
    return static_cast<int32_t>(n);
  }
  int32_t storageWrite(const char* fullPath, const uint8_t* data, size_t len) override {
    files[fullPath].assign(data, data + len);
    return static_cast<int32_t>(len);
  }
  bool storageExists(const char* fullPath) override { return files.find(fullPath) != files.end(); }
  bool storageDelete(const char* fullPath) override { return files.erase(fullPath) > 0; }

  // Hardware & Time
  uint32_t timeMillis() override { return nowMs; }
  int64_t timeEpoch() override { return epochSec; }
  int32_t batteryPct() override { return battery; }
  void beep(uint32_t freqHz, uint32_t) override { beepFreqs.push_back(freqHz); }
  uint32_t randomU32() override {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
  }
  const char* boardName() override { return board.c_str(); }

  // Network
  int32_t httpGet(const char* url, uint8_t* out, size_t cap, int32_t& outStatus) override {
    ++httpCalls;
    if (failHttp) {
      outStatus = 0;
      return kErrNet;
    }
    outStatus = nextHttpStatus;
    auto it = httpResponses.find(url);
    if (it == httpResponses.end()) {
      // Allow wildcard "*" default mock response.
      it = httpResponses.find("*");
      if (it == httpResponses.end()) return kErrNet;
    }
    const size_t n = std::min(it->second.size(), cap);
    if (n > 0) std::memcpy(out, it->second.data(), n);
    return static_cast<int32_t>(n);
  }

  // Lifecycle
  void requestUpdate() override { ++updateRequests; }
  void leave() override { ++leaveCount; }
  void log(int32_t, const char* msg) override { logs.emplace_back(msg); }
};

}  // namespace sdapps
