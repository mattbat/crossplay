#include "SdAppLauncherActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>

#include "../../activities/ActivityManager.h"
#include "../../components/UITheme.h"
#include "../Shelf.h"
#include "../ui/ToyboxFonts.h"
#include "SdAppActivity.h"
#include "SdAppSandbox.h"
#include "fontIds.h"

namespace {

constexpr char kAppsRoot[] = "/apps";
constexpr size_t kMaxManifestBytes = 4096;
constexpr int kRowHeight = 64;

}  // namespace

std::unique_ptr<Activity> SdAppLauncherActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<SdAppLauncherActivity>(renderer, mappedInput);
}

void SdAppLauncherActivity::scanCard() {
  entries_.clear();
  selected_ = 0;

  HalFile root = Storage.open(kAppsRoot);
  if (!root || !root.isDirectory()) return;

  for (HalFile child = root.openNextFile(); child; child = root.openNextFile()) {
    if (!child.isDirectory()) continue;
    char slug[64] = {};
    if (child.getName(slug, sizeof(slug)) == 0 || !sdapps::isValidSlug(slug)) continue;

    char manifestPath[160];
    if (!sdapps::resolveAppFilePath(kAppsRoot, slug, "manifest.json", manifestPath, sizeof(manifestPath))) continue;

    std::string raw;
    if (!Storage.readFileToString("SDAPP", manifestPath, kMaxManifestBytes, raw)) continue;

    sdapps::Manifest manifest;
    const auto err = sdapps::parseManifest(raw.data(), raw.size(), manifest);
    if (err != sdapps::ManifestError::Ok) {
      LOG_ERR("SDAPP", "Skipping %s: %s", manifestPath, sdapps::manifestErrorName(err));
      continue;
    }

    entries_.push_back(Entry{std::string(slug), manifest});
  }

  std::sort(entries_.begin(), entries_.end(),
            [](const Entry& a, const Entry& b) { return std::string(a.manifest.title) < std::string(b.manifest.title); });
}

void SdAppLauncherActivity::openSelected() {
  if (entries_.empty() || selected_ < 0 || selected_ >= static_cast<int>(entries_.size())) return;
  const Entry& e = entries_[static_cast<size_t>(selected_)];
  auto act = SdAppActivity::create(renderer, mappedInput, kAppsRoot, e.slug, e.manifest);
  if (act) {
    activityManager.replaceActivity(std::move(act));
  }
}

void SdAppLauncherActivity::onEnter() {
  Activity::onEnter();
  RenderLock lock;
  toybox::ensureFonts(renderer);
  scanCard();
  requestUpdate();
}

void SdAppLauncherActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    shelf::leave(renderer, mappedInput);
    return;
  }

  if (entries_.empty()) return;

  const int count = static_cast<int>(entries_.size());
  if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    selected_ = (selected_ + count - 1) % count;
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    selected_ = (selected_ + 1) % count;
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    openSelected();
    return;
  }

  int tx = 0, ty = 0;
  if (mappedInput.wasScreenTapped(tx, ty)) {
    const auto& m = UITheme::getInstance().getMetrics();
    const int listTop = m.topPadding + m.headerHeight + m.verticalSpacing;
    if (ty >= listTop) {
      const int idx = (ty - listTop) / kRowHeight;
      if (idx >= 0 && idx < count) {
        selected_ = idx;
        openSelected();
      }
    }
  }
}

void SdAppLauncherActivity::render(RenderLock&&) {
  const auto& m = UITheme::getInstance().getMetrics();
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();

  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, m.topPadding, sw, m.headerHeight}, "SD APPS");

  const int listTop = m.topPadding + m.headerHeight + m.verticalSpacing;
  const int listBottom = sh - m.buttonHintsHeight - m.verticalSpacing;

  if (entries_.empty()) {
    UITheme::drawCenteredWrappedText(
        renderer, Rect{20, listTop, sw - 40, listBottom - listTop}, UI_12_FONT_ID,
        "No SD apps found. Copy app folders (manifest.json + app.wasm) to /apps/<name>/ on the SD card.", 6);
  } else {
    const int maxRows = std::max(1, (listBottom - listTop) / kRowHeight);
    const int first = selected_ >= maxRows ? selected_ - maxRows + 1 : 0;
    for (int i = 0; i < maxRows && first + i < static_cast<int>(entries_.size()); ++i) {
      const int idx = first + i;
      const Entry& e = entries_[static_cast<size_t>(idx)];
      const int y = listTop + i * kRowHeight;
      const bool sel = (idx == selected_);
      if (sel) {
        renderer.fillRect(16, y + 4, sw - 32, kRowHeight - 8, true);
      } else {
        renderer.drawRect(16, y + 4, sw - 32, kRowHeight - 8, true);
      }
      renderer.drawText(UI_12_FONT_ID, 28, y + 16, e.manifest.title, !sel);
      if (e.manifest.version[0] != '\0') {
        const int vw = renderer.getTextWidth(UI_10_FONT_ID, e.manifest.version);
        renderer.drawText(UI_10_FONT_ID, sw - 28 - vw, y + 20, e.manifest.version, !sel);
      }
    }
  }

  const auto labels = mappedInput.mapLabels("Back", entries_.empty() ? "" : "Open", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
