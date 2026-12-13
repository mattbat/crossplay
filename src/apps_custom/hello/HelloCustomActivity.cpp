#include "HelloCustomActivity.h"

#include <Memory.h>

#include "../../apps_local/Shelf.h"
#include "../../components/UITheme.h"
#include "fontIds.h"

std::unique_ptr<Activity> HelloCustomActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<HelloCustomActivity>(renderer, mappedInput);
}

void HelloCustomActivity::onEnter() {
  Activity::onEnter();
  requestUpdate();
}

void HelloCustomActivity::loop() {
  // Never hardcode a destination for Back; shelf::leave() returns to the
  // folder ("My Apps") that launched this app.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    shelf::leave(renderer, mappedInput);
  }
}

void HelloCustomActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();

  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, sw, metrics.headerHeight}, "Hello Sticky");

  const int bodyY = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const int bodyH = sh - bodyY - metrics.buttonHintsHeight - metrics.verticalSpacing;
  UITheme::drawCenteredWrappedText(
      renderer, Rect{0, bodyY, sw, bodyH}, UI_12_FONT_ID,
      "Custom apps folder is wired up. Copy src/apps_custom/hello/ and register it in CustomShelf.h.", 4);

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer();
}
