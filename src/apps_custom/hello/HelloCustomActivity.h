#pragma once

#include <memory>

#include "../../activities/Activity.h"

// Starter custom app for the third Home folder ("My Apps").
// Copy this directory under src/apps_custom/, rename the class, and register
// one row in src/apps_custom/CustomShelf.h.
class HelloCustomActivity final : public Activity {
 public:
  HelloCustomActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("HelloCustom", renderer, mappedInput) {}
  ~HelloCustomActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
};
