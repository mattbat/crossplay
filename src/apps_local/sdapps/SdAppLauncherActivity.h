#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../../activities/Activity.h"
#include "SdAppManifest.h"

// Launcher row ("SD APPS") inside CrossPlay's Apps folder.
// Scans `/apps/<slug>/manifest.json` on the SD card and launches any valid
// WebAssembly app via SdAppActivity.
class SdAppLauncherActivity final : public Activity {
 public:
  SdAppLauncherActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("SdApps", renderer, mappedInput) {}
  ~SdAppLauncherActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Entry {
    std::string slug;
    sdapps::Manifest manifest;
  };

  void scanCard();
  void openSelected();

  std::vector<Entry> entries_;
  int selected_ = 0;
};
