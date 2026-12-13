#pragma once

#include <GfxRenderer.h>

#include <memory>
#include <string>

#include "../../activities/Activity.h"
#include "SdAppManifest.h"
#include "WasmRuntime.h"

// Runs a single WebAssembly app loaded from `<appsRoot>/<slug>/<entry>` on the
// SD card. Allocates the wasm3 runtime (in PSRAM on ESP32-S3) in onEnter() and
// frees it completely in onExit(), restoring panel orientation and silencing
// the buzzer if used.
class SdAppActivity final : public Activity {
 public:
  SdAppActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string appsRoot, std::string slug,
                sdapps::Manifest manifest);
  ~SdAppActivity() override;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                          std::string appsRoot, std::string slug, sdapps::Manifest manifest);

  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  class Backend;

  void enterFault(const std::string& message);

  std::string appsRoot_;
  std::string slug_;
  sdapps::Manifest manifest_;

  GfxRenderer::Orientation savedOrientation_ = GfxRenderer::Portrait;
  std::unique_ptr<Backend> backend_;
  std::unique_ptr<sdapps::WasmRuntime> runtime_;
  bool faulted_ = false;
  bool leaveRequested_ = false;
  std::string faultMessage_;
};
