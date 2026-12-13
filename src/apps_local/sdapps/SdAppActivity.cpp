#include "SdAppActivity.h"

// clang-format off
// HttpDownloader.h must precede Arduino/SdFat headers to avoid lwip macro collisions.
#include "../../network/HttpDownloader.h"
#include <Arduino.h>
#include <BatteryMonitor.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
// clang-format on

#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <vector>

#include "../../activities/ActivityManager.h"
#include "../../components/UITheme.h"
#include "../ClockFloor.h"
#include "../Shelf.h"
#include "../ui/ToyboxFonts.h"
#include "SdAppLauncherActivity.h"
#include "SdAppSandbox.h"
#include "fontIds.h"

#if __has_include(<Buzzer.h>)
#include <Buzzer.h>
#define SDAPP_HAS_BUZZER 1
#endif

namespace {

constexpr size_t kMaxWasmFileBytes = 512 * 1024;
constexpr size_t kMaxStorageFileBytes = 64 * 1024;

GfxRenderer::Orientation toRendererOrientation(const sdapps::Orientation o) {
  switch (o) {
    case sdapps::Orientation::Landscape:
      return GfxRenderer::LandscapeCounterClockwise;
    case sdapps::Orientation::PortraitFlipped:
      return GfxRenderer::PortraitInverted;
    case sdapps::Orientation::LandscapeFlipped:
      return GfxRenderer::LandscapeClockwise;
    case sdapps::Orientation::Portrait:
    default:
      return GfxRenderer::Portrait;
  }
}

int fontIdFor(const sdapps::FontRole role) {
  switch (role) {
    case sdapps::FontRole::Small:
      return UI_10_FONT_ID;
    case sdapps::FontRole::Body:
      return UI_12_FONT_ID;
    case sdapps::FontRole::Heading:
      return toybox::kUiFontId;
    case sdapps::FontRole::Display:
      return toybox::kHugeFontId;
  }
  return UI_12_FONT_ID;
}

MappedInputManager::Button toMappedButton(const sdapps::ButtonId btn) {
  switch (btn) {
    case sdapps::ButtonId::Back:
      return MappedInputManager::Button::Back;
    case sdapps::ButtonId::Confirm:
      return MappedInputManager::Button::Confirm;
    case sdapps::ButtonId::Up:
      return MappedInputManager::Button::Up;
    case sdapps::ButtonId::Down:
      return MappedInputManager::Button::Down;
    case sdapps::ButtonId::Left:
      return MappedInputManager::Button::Left;
    case sdapps::ButtonId::Right:
      return MappedInputManager::Button::Right;
  }
  return MappedInputManager::Button::Back;
}

HalDisplay::RefreshMode toRefreshMode(const sdapps::RefreshMode mode) {
  switch (mode) {
    case sdapps::RefreshMode::Half:
      return HalDisplay::HALF_REFRESH;
    case sdapps::RefreshMode::Full:
      return HalDisplay::FULL_REFRESH;
    case sdapps::RefreshMode::Fast:
    default:
      return HalDisplay::FAST_REFRESH;
  }
}

void drawCircleMidpoint(const GfxRenderer& renderer, const int cx, const int cy, const int r, const bool black,
                        const bool filled) {
  if (r <= 0) return;
  int x = r;
  int y = 0;
  int err = 1 - r;
  while (x >= y) {
    if (filled) {
      renderer.drawLine(cx - x, cy + y, cx + x, cy + y, black);
      renderer.drawLine(cx - x, cy - y, cx + x, cy - y, black);
      renderer.drawLine(cx - y, cy + x, cx + y, cy + x, black);
      renderer.drawLine(cx - y, cy - x, cx + y, cy - x, black);
    } else {
      renderer.drawPixel(cx + x, cy + y, black);
      renderer.drawPixel(cx + y, cy + x, black);
      renderer.drawPixel(cx - y, cy + x, black);
      renderer.drawPixel(cx - x, cy + y, black);
      renderer.drawPixel(cx - x, cy - y, black);
      renderer.drawPixel(cx - y, cy - x, black);
      renderer.drawPixel(cx + y, cy - x, black);
      renderer.drawPixel(cx + x, cy - y, black);
    }
    ++y;
    if (err < 0) {
      err += 2 * y + 1;
    } else {
      --x;
      err += 2 * (y - x) + 1;
    }
  }
}

void ensureParentDir(const char* filePath) {
  const char* slash = std::strrchr(filePath, '/');
  if (slash == nullptr || slash == filePath) return;
  std::string dir(filePath, static_cast<size_t>(slash - filePath));
  Storage.ensureDirectoryExists(dir.c_str());
}

}  // namespace

class SdAppActivity::Backend final : public sdapps::HostBackend {
 public:
  Backend(SdAppActivity& owner, GfxRenderer& renderer, MappedInputManager& mappedInput)
      : owner_(owner), renderer_(renderer), mappedInput_(mappedInput) {}

  ~Backend() override { stopBuzzer(); }

  void initHardware() {
#ifdef SDAPP_HAS_BUZZER
    hasBuzzer_ = buzzer_.begin();
#endif
  }

  void stopBuzzer() {
#ifdef SDAPP_HAS_BUZZER
    if (hasBuzzer_) {
      buzzer_.noTone();
      buzzer_.end();
      hasBuzzer_ = false;
    }
#endif
    toneHz_ = 0;
  }

  void pollTouchOncePerLoop() {
    hasTouch_ = false;
    int x = 0, y = 0;
    if (mappedInput_.wasScreenLongPress(x, y)) {
      touch_ = {static_cast<int32_t>(sdapps::TouchType::Hold), x, y, 0, 0};
      hasTouch_ = true;
      return;
    }
    if (mappedInput_.wasScreenTapped(x, y)) {
      const sdapps::TouchType kind =
          mappedInput_.tapWasHeldLong() ? sdapps::TouchType::Hold : sdapps::TouchType::Tap;
      touch_ = {static_cast<int32_t>(kind), x, y, 0, 0};
      hasTouch_ = true;
      return;
    }
    int sx = 0, sy = 0;
    const auto dir = mappedInput_.wasSwipe(&sx, &sy);
    if (dir != MappedInputManager::SwipeDir::None) {
      int dx = 0, dy = 0;
      if (dir == MappedInputManager::SwipeDir::Left) dx = -1;
      if (dir == MappedInputManager::SwipeDir::Right) dx = 1;
      if (dir == MappedInputManager::SwipeDir::Up) dy = -1;
      if (dir == MappedInputManager::SwipeDir::Down) dy = 1;
      touch_ = {static_cast<int32_t>(sdapps::TouchType::Swipe), sx, sy, dx, dy};
      hasTouch_ = true;
    }
  }

  // --- Display ---
  int32_t displayWidth() override { return renderer_.getScreenWidth(); }
  int32_t displayHeight() override { return renderer_.getScreenHeight(); }
  void displaySetOrientation(const sdapps::Orientation orient) override {
    renderer_.setOrientation(toRendererOrientation(orient));
  }
  void displayClear(const bool black) override { renderer_.clearScreen(black ? 0x00 : 0xFF); }
  void displayPixel(const int32_t x, const int32_t y, const bool black) override { renderer_.drawPixel(x, y, black); }
  void displayLine(const int32_t x0, const int32_t y0, const int32_t x1, const int32_t y1,
                   const bool black) override {
    renderer_.drawLine(x0, y0, x1, y1, black);
  }
  void displayRect(const int32_t x, const int32_t y, const int32_t w, const int32_t h, const bool black) override {
    renderer_.drawRect(x, y, w, h, black);
  }
  void displayFillRect(const int32_t x, const int32_t y, const int32_t w, const int32_t h,
                       const bool black) override {
    renderer_.fillRect(x, y, w, h, black);
  }
  void displayCircle(const int32_t cx, const int32_t cy, const int32_t r, const bool black) override {
    drawCircleMidpoint(renderer_, cx, cy, r, black, false);
  }
  void displayFillCircle(const int32_t cx, const int32_t cy, const int32_t r, const bool black) override {
    drawCircleMidpoint(renderer_, cx, cy, r, black, true);
  }
  int32_t displayText(const int32_t x, const int32_t y, const char* text, const sdapps::FontRole font,
                      const bool black) override {
    const int fid = fontIdFor(font);
    renderer_.drawText(fid, x, y, text, black);
    return renderer_.getTextWidth(fid, text);
  }
  int32_t displayMeasureText(const char* text, const sdapps::FontRole font) override {
    return renderer_.getTextWidth(fontIdFor(font), text);
  }
  void displayHeader(const char* title) override {
    const auto& m = UITheme::getInstance().getMetrics();
    GUI.drawHeader(renderer_, Rect{0, m.topPadding, renderer_.getScreenWidth(), m.headerHeight}, title);
  }
  void displayButtonHints(const char* b1, const char* b2, const char* b3, const char* b4) override {
    const auto labels = mappedInput_.mapLabels(b1, b2, b3, b4);
    GUI.drawButtonHints(renderer_, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }
  void displayFlush(const sdapps::RefreshMode mode) override { renderer_.displayBuffer(toRefreshMode(mode)); }

  // --- Input ---
  bool inputButtonReleased(const sdapps::ButtonId btn) override {
    return mappedInput_.wasReleased(toMappedButton(btn));
  }
  bool inputButtonPressed(const sdapps::ButtonId btn) override { return mappedInput_.wasPressed(toMappedButton(btn)); }
  bool inputButtonHeld(const sdapps::ButtonId btn) override { return mappedInput_.isPressed(toMappedButton(btn)); }
  bool inputPollTouch(sdapps::TouchEvent& out) override {
    if (!hasTouch_) return false;
    out = touch_;
    hasTouch_ = false;
    return true;
  }

  // --- Jailed Storage ---
  int32_t storageRead(const char* fullPath, uint8_t* out, const size_t cap) override {
    if (!Storage.exists(fullPath)) return sdapps::kErrNotFound;
    std::string data;
    const size_t limit = std::min(cap, kMaxStorageFileBytes);
    if (!Storage.readFileToString("SDAPP", fullPath, limit, data)) return sdapps::kErrIo;
    const size_t copyLen = std::min(data.size(), cap);
    if (copyLen > 0) std::memcpy(out, data.data(), copyLen);
    return static_cast<int32_t>(copyLen);
  }
  int32_t storageWrite(const char* fullPath, const uint8_t* data, const size_t len) override {
    if (len > kMaxStorageFileBytes) return sdapps::kErrTooLarge;
    ensureParentDir(fullPath);
    HalFile f;
    if (!Storage.openFileForWrite("SDAPP", fullPath, f)) return sdapps::kErrIo;
    const size_t written = len > 0 ? f.write(data, len) : 0;
    f.close();
    if (written != len) return sdapps::kErrIo;
    return static_cast<int32_t>(written);
  }
  bool storageExists(const char* fullPath) override { return Storage.exists(fullPath); }
  bool storageDelete(const char* fullPath) override { return Storage.remove(fullPath); }

  // --- Hardware & Time ---
  uint32_t timeMillis() override { return static_cast<uint32_t>(millis()); }
  int64_t timeEpoch() override {
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    return clockfloor::trusted(now) ? now : 0;
  }
  int32_t batteryPct() override {
#if defined(SIMULATOR)
    return -1;
#else
    static const BatteryMonitor battery;
    uint16_t pct = 0;
    if (!battery.readPercentageChecked(pct)) return -1;
    if (pct == 0 && battery.readMillivolts() == 0) return -1;
    return static_cast<int32_t>(pct);
#endif
  }
  void beep(const uint32_t freqHz, const uint32_t durationMs) override {
#ifdef SDAPP_HAS_BUZZER
    if (!hasBuzzer_) return;
    if (freqHz == 0) {
      if (toneHz_ != 0) buzzer_.noTone();
      toneHz_ = 0;
      return;
    }
    if (durationMs == 0) {
      if (toneHz_ != freqHz) {
        buzzer_.tone(freqHz, 0);
        toneHz_ = freqHz;
      }
    } else {
      buzzer_.tone(freqHz, durationMs);
      toneHz_ = 0;
    }
#else
    (void)freqHz;
    (void)durationMs;
#endif
  }
  uint32_t randomU32() override {
#if defined(ARDUINO_ARCH_ESP32)
    return static_cast<uint32_t>(esp_random());
#else
    rngState_ ^= rngState_ << 13;
    rngState_ ^= rngState_ >> 17;
    rngState_ ^= rngState_ << 5;
    return rngState_;
#endif
  }
  const char* boardName() override {
#if defined(FREEINK_DEVICE_STICKY)
    return "sticky";
#elif defined(FREEINK_DEVICE_X4PRO)
    return "x4pro";
#elif defined(FREEINK_DEVICE_PAPERMONO)
    return "papermono";
#elif defined(FREEINK_DEVICE_EEGO_A4)
    return "eego_a4";
#elif defined(FREEINK_DEVICE_PICCO)
    return "picco";
#elif defined(SIMULATOR)
    return "simulator";
#else
    return "unknown";
#endif
  }

  // --- Network (permission already enforced by WasmRuntime) ---
  int32_t httpGet(const char* url, uint8_t* out, const size_t cap, int32_t& outStatus) override {
    outStatus = 0;
    size_t written = 0;
    bool overflow = false;
    int status = 0;
    HttpDownloader::FetchOptions opts;
    opts.statusOut = &status;
    const bool ok = HttpDownloader::fetchUrl(
        std::string(url),
        [&](const uint8_t* chunk, const size_t len) {
          if (written + len > cap) {
            const size_t avail = cap - written;
            if (avail > 0) {
              std::memcpy(out + written, chunk, avail);
              written += avail;
            }
            overflow = true;
            return false;
          }
          std::memcpy(out + written, chunk, len);
          written += len;
          return true;
        },
        opts);
    outStatus = static_cast<int32_t>(status);
    if (!ok && !overflow) return sdapps::kErrNet;
    return static_cast<int32_t>(written);
  }

  // --- Lifecycle & Logging ---
  void requestUpdate() override { owner_.requestUpdate(); }
  void leave() override { owner_.leaveRequested_ = true; }
  void log(const int32_t level, const char* msg) override {
    if (level >= 2) {
      LOG_ERR("SDAPP", "[%s] %s", owner_.slug_.c_str(), msg);
    } else {
      LOG_INF("SDAPP", "[%s] %s", owner_.slug_.c_str(), msg);
    }
  }

 private:
  SdAppActivity& owner_;
  GfxRenderer& renderer_;
  MappedInputManager& mappedInput_;
  sdapps::TouchEvent touch_{};
  bool hasTouch_ = false;
  uint32_t toneHz_ = 0;
#if !defined(ARDUINO_ARCH_ESP32)
  uint32_t rngState_ = 0x243F6A88u;
#endif
#ifdef SDAPP_HAS_BUZZER
  Buzzer buzzer_;
  bool hasBuzzer_ = false;
#endif
};

SdAppActivity::SdAppActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string appsRoot,
                             std::string slug, sdapps::Manifest manifest)
    : Activity("SdApp", renderer, mappedInput),
      appsRoot_(std::move(appsRoot)),
      slug_(std::move(slug)),
      manifest_(manifest) {}

SdAppActivity::~SdAppActivity() = default;

std::unique_ptr<Activity> SdAppActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                std::string appsRoot, std::string slug, sdapps::Manifest manifest) {
  return makeUniqueNoThrow<SdAppActivity>(renderer, mappedInput, std::move(appsRoot), std::move(slug), manifest);
}

void SdAppActivity::enterFault(const std::string& message) {
  faulted_ = true;
  faultMessage_ = message;
  LOG_ERR("SDAPP", "%s: %s", slug_.c_str(), message.c_str());
  renderer.setOrientation(savedOrientation_);
  if (backend_) backend_->stopBuzzer();
  requestUpdate();
}

void SdAppActivity::onEnter() {
  Activity::onEnter();
  RenderLock lock;
  toybox::ensureFonts(renderer);
  savedOrientation_ = renderer.getOrientation();

  backend_ = makeUniqueNoThrow<Backend>(*this, renderer, mappedInput);
  runtime_ = makeUniqueNoThrow<sdapps::WasmRuntime>();
  if (!backend_ || !runtime_) {
    enterFault("Out of memory allocating SD app runtime.");
    return;
  }
  backend_->initHardware();

  char wasmPath[256];
  if (!sdapps::resolveAppFilePath(appsRoot_.c_str(), slug_.c_str(), manifest_.entry, wasmPath, sizeof(wasmPath))) {
    enterFault("Invalid entry path in manifest.json.");
    return;
  }

  std::string raw;
  if (!Storage.readFileToString("SDAPP", wasmPath, kMaxWasmFileBytes, raw)) {
    enterFault(std::string("Could not read ") + wasmPath);
    return;
  }

  sdapps::RuntimeConfig cfg;
  cfg.appsRoot = appsRoot_.c_str();
  cfg.slug = slug_.c_str();

  if (!runtime_->load(reinterpret_cast<const uint8_t*>(raw.data()), raw.size(), manifest_, cfg, *backend_)) {
    enterFault(runtime_->lastError());
    return;
  }

  renderer.setOrientation(toRendererOrientation(manifest_.orientation));
  if (!runtime_->callEnter()) {
    enterFault(runtime_->lastError());
    return;
  }
  requestUpdate();
}

void SdAppActivity::onExit() {
  if (runtime_ && runtime_->isLoaded() && !faulted_) {
    runtime_->callExit();
  }
  if (backend_) backend_->stopBuzzer();
  renderer.setOrientation(savedOrientation_);
  runtime_.reset();
  backend_.reset();
  Activity::onExit();
}

void SdAppActivity::prepareForSleep() {
  if (runtime_ && runtime_->isLoaded() && !faulted_) {
    runtime_->callSleep();
  }
}

void SdAppActivity::loop() {
  if (leaveRequested_) {
    activityManager.replaceActivity(SdAppLauncherActivity::create(renderer, mappedInput));
    return;
  }

  if (faulted_) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      activityManager.replaceActivity(SdAppLauncherActivity::create(renderer, mappedInput));
    }
    return;
  }

  if (backend_) backend_->pollTouchOncePerLoop();

  if (runtime_ && runtime_->isLoaded()) {
    if (!runtime_->callLoop()) {
      enterFault(runtime_->lastError());
      return;
    }
    if (leaveRequested_) {
      activityManager.replaceActivity(SdAppLauncherActivity::create(renderer, mappedInput));
    }
  }
}

void SdAppActivity::render(RenderLock&&) {
  if (faulted_ || !runtime_ || !runtime_->isLoaded()) {
    const auto& m = UITheme::getInstance().getMetrics();
    const int sw = renderer.getScreenWidth();
    const int sh = renderer.getScreenHeight();
    renderer.clearScreen();
    GUI.drawHeader(renderer, Rect{0, m.topPadding, sw, m.headerHeight}, manifest_.title);
    const int bodyY = m.topPadding + m.headerHeight + m.verticalSpacing;
    const int bodyH = sh - bodyY - m.buttonHintsHeight - m.verticalSpacing;
    UITheme::drawCenteredWrappedText(renderer, Rect{16, bodyY, sw - 32, bodyH}, UI_12_FONT_ID, faultMessage_.c_str(),
                                     6);
    const auto labels = mappedInput.mapLabels("Back", "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer();
    return;
  }

  if (!runtime_->callRender()) {
    enterFault(runtime_->lastError());
  }
}
