// Freestanding screen rendering and hit-testing tests for HiveScreens.
// Compiles with only FreeInkUI + Icons SDK (no GfxRenderer, no Arduino).

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/apps_local/hive/HiveScreens.h"

namespace fui = freeink::ui;

namespace {

int checksRun = 0;
int checksFailed = 0;

void check(const bool cond, const char* expr, const int line) {
  ++checksRun;
  if (cond) return;
  ++checksFailed;
  std::printf("FAIL test_hivescreens.cpp:%d  %s\n", line, expr);
}

#define CHECK(expr) check((expr), #expr, __LINE__)

class FakeTarget final : public fui::DrawTarget {
 public:
  struct TextRun {
    fui::Rect rect;
    std::string text;
    fui::Color color;
  };
  std::vector<TextRun> texts;
  int triangleCount = 0;
  int bitmapCount = 0;

  void fill(fui::Rect, fui::Paint, uint8_t = 0, uint8_t = fui::CornersAll) override {}
  void stroke(fui::Rect, fui::Paint, uint8_t, uint8_t = 0, uint8_t = fui::CornersAll) override {}
  void line(fui::Point, fui::Point, uint8_t, fui::Paint) override {}
  void triangle(fui::Point, fui::Point, fui::Point, fui::Paint) override { ++triangleCount; }
  void text(fui::Rect rect, const char* str, fui::TextStyle style) override {
    if (str == nullptr) return;
    texts.push_back(TextRun{rect, std::string(str), style.color});
  }
  void bitmap(fui::Rect, fui::BitmapRef, fui::BitmapMode, fui::Paint = fui::Paint::solid(fui::Color::Black),
              fui::Rotation = fui::Rotation::None) override {
    ++bitmapCount;
  }
  fui::Size measureText(fui::FontId font, const char* str, fui::TextStyle) const override {
    const int16_t lh = lineHeight(font);
    const int16_t charW = font == toybox::kDisplayFont ? 14 : (font == toybox::kUiFont ? 10 : 7);
    const int16_t len = str != nullptr ? static_cast<int16_t>(std::strlen(str)) : 0;
    return fui::Size{static_cast<int16_t>(len * charW), lh};
  }
  int16_t lineHeight(fui::FontId font) const override {
    if (font == toybox::kDisplayFont) return toybox::kDisplayCut.lineHeight;
    if (font == toybox::kUiFont) return toybox::kUiCut.lineHeight;
    return toybox::kTileCut.lineHeight;
  }
};

fui::DeviceContext portraitDevice(const int16_t w = 480, const int16_t h = 800) {
  fui::DeviceContext dc;
  dc.width = w;
  dc.height = h;
  dc.safeArea = fui::Insets{10, 0, 0, 0};
  return dc;
}

bool allTextsAscii(const FakeTarget& t) {
  for (const auto& run : t.texts) {
    for (unsigned char c : run.text) {
      if (c < 0x20 || c > 0x7E) return false;
    }
  }
  return true;
}

bool hasTextContaining(const FakeTarget& t, const char* needle) {
  for (const auto& run : t.texts) {
    if (run.text.find(needle) != std::string::npos) return true;
  }
  return false;
}

fui::ActionEvent tapRectCenter(toybox::Interactions& interactions, const fui::Rect& r) {
  fui::InputSnapshot in;
  in.touchReleased = true;
  in.touchX = static_cast<int16_t>(r.x + r.width / 2);
  in.touchY = static_cast<int16_t>(r.y + r.height / 2);
  return interactions.route(in);
}

void testHexGeometryRoundTrip() {
  const fui::DeviceContext dc = portraitDevice(480, 800);
  const fui::Rect vp = hiveui::boardViewportRect(dc);

  hive::Game g;
  hive::reset(g);
  CHECK(hive::applyMove(g, hive::Move::place(hive::kWhiteQueen, 0, 0)));
  CHECK(hive::applyMove(g, hive::Move::place(hive::kBlackQueen, 1, 0)));
  CHECK(hive::applyMove(g, hive::Move::place(8, -1, 0)));
  CHECK(hive::applyMove(g, hive::Move::place(19, 2, 0)));

  // Normal zoom + panned + wide stretched hive (clamped to min hex size 11 -> 44px!).
  for (int panC = -2; panC <= 2; panC += 2) {
    for (int panR = -1; panR <= 1; ++panR) {
      const hiveui::HexLayout layout =
          hiveui::computeHexLayout(vp, g.pieces, panC, panR, true, hiveui::kBoardMinHexA, hiveui::kBoardMaxHexA);
      CHECK(layout.a >= hiveui::kBoardMinHexA && layout.a <= hiveui::kBoardMaxHexA);

      for (int8_t q = -2; q <= 2; ++q) {
        for (int8_t r = -2; r <= 2; ++r) {
          int16_t cx = 0, cy = 0;
          hiveui::hexCentre(layout, q, r, cx, cy);
          if (!vp.contains(cx, cy)) continue;
          int8_t outQ = 99, outR = 99;
          CHECK(hiveui::pixelToHex(layout, cx, cy, outQ, outR));
          CHECK(outQ == q && outR == r);
          // Slightly off-center inside the same hex still hits (q, r).
          CHECK(hiveui::pixelToHex(layout, cx + layout.a / 2, cy + layout.h / 3, outQ, outR));
          CHECK(outQ == q && outR == r);
        }
      }

      // Taps outside viewport must return false.
      int8_t oq = 0, or_ = 0;
      CHECK(!hiveui::pixelToHex(layout, vp.x - 5, vp.y + 10, oq, or_));
      CHECK(!hiveui::pixelToHex(layout, vp.x + 10, vp.y - 5, oq, or_));
      CHECK(!hiveui::pixelToHex(layout, vp.x + 10, vp.bottom() + 5, oq, or_));
    }
  }

  // Wide hive of 15 hexes in a row clamps to minHexA (11 -> 44px) and triggers needsConfirm!
  hive::Game wide;
  hive::reset(wide);
  for (int i = 0; i < 15; ++i) {
    wide.pieces[i] = hive::PiecePos{static_cast<int8_t>(i - 7), 0, 0};
  }
  const hiveui::HexLayout wideLayout =
      hiveui::computeHexLayout(vp, wide.pieces, 0, 0, true, hiveui::kBoardMinHexA, hiveui::kBoardMaxHexA);
  CHECK(wideLayout.a == hiveui::kBoardMinHexA);
  CHECK(hiveui::needsConfirm(wideLayout));
  CHECK(wideLayout.pannedOrClipped);
}

void testMenuAndSettingsScreens() {
  for (const fui::DeviceContext dc : {portraitDevice(480, 800), portraitDevice(552, 768)}) {
    FakeTarget target;
    toybox::Interactions interactions;
    fui::InputSnapshot noIn{};

    hiveui::MenuModel m;
    m.wins = 5;
    m.losses = 2;
    m.draws = 1;
    m.inProgress = true;
    m.moveNumber = 14;
    {
      toybox::Frame frame(target, dc, noIn, interactions);
      toybox::Screen screen(frame);
      hiveui::buildMenu(screen, m);
    }
    CHECK(!interactions.overflowed());
    CHECK(allTextsAscii(target));
    CHECK(hasTextContaining(target, "5W  2L  1D"));
    CHECK(hasTextContaining(target, "RESUME GAME"));
    CHECK(hasTextContaining(target, "PLAY NEARBY"));
    CHECK(hasTextContaining(target, "HOW TO PLAY"));
    CHECK(target.triangleCount > 0);  // ornament hexes drawn

    // Settings screen.
    FakeTarget stTarget;
    toybox::Interactions stInter;
    hiveui::SettingsModel sm;
    sm.opponent = hive::Opponent::Computer;
    sm.level = hive::Level::Hard;
    sm.playAs = hive::kBlack;
    {
      toybox::Frame frame(stTarget, dc, noIn, stInter);
      toybox::Screen screen(frame);
      hiveui::buildSettings(screen, sm);
    }
    CHECK(!stInter.overflowed());
    CHECK(allTextsAscii(stTarget));
    CHECK(hasTextContaining(stTarget, "HARD"));
    CHECK(hasTextContaining(stTarget, "BLACK"));
  }
}

void testBoardScreenControlsAndBadges() {
  const fui::DeviceContext dc = portraitDevice(480, 800);
  FakeTarget target;
  toybox::Interactions interactions;
  fui::InputSnapshot noIn{};

  hiveui::BoardModel bm;
  hive::reset(bm.game);
  CHECK(hive::applyMove(bm.game, hive::Move::place(hive::kWhiteQueen, 0, 0)));
  CHECK(hive::applyMove(bm.game, hive::Move::place(hive::kBlackQueen, 1, 0)));
  CHECK(hive::applyMove(bm.game, hive::Move::place(1, -1, 0)));
  CHECK(hive::applyMove(bm.game, hive::Move::place(12, 2, 0)));
  CHECK(hive::applyMove(bm.game, hive::Move::slide(1, 0, 0)));  // Stack x2 covering White Queen!

  bm.seat = hive::kBlack;
  bm.yourTurn = true;
  bm.selectedReserveBug = static_cast<int>(hive::Bug::Ant);
  bm.legalDestCount = hive::generatePlacements(bm.game, hive::kBlack, bm.legalDests);
  bm.hasInspected = true;
  bm.inspected = hive::HexCoord{0, 0};

  {
    toybox::Frame frame(target, dc, noIn, interactions);
    toybox::Screen screen(frame);
    hiveui::buildBoard(screen, bm);
  }
  CHECK(!interactions.overflowed());
  CHECK(allTextsAscii(target));
  CHECK(hasTextContaining(target, "x2"));
  CHECK(hasTextContaining(target, "WQ"));
  CHECK(hasTextContaining(target, "STACK:"));
  CHECK(target.bitmapCount >= 5);  // Reserve icons + piece icons

  // Verify RULES, Pan arrows, and Reserve bug buttons are all registered and routable!
  bool foundRules = false, foundPanL = false, foundPanR = false, foundAntReserve = false;
  paintclock::notePainted();
  for (size_t i = 0; i < interactions.count(); ++i) {
    const auto& entry = interactions.data()[i];
    if (entry.action == hiveui::ActionHowTo) {
      foundRules = true;
      CHECK(tapRectCenter(interactions, entry.rect).action == hiveui::ActionHowTo);
    } else if (entry.action == hiveui::ActionPanLeft) {
      foundPanL = true;
      CHECK(tapRectCenter(interactions, entry.rect).action == hiveui::ActionPanLeft);
    } else if (entry.action == hiveui::ActionPanRight) {
      foundPanR = true;
      CHECK(tapRectCenter(interactions, entry.rect).action == hiveui::ActionPanRight);
    } else if (entry.action == hiveui::ActionReserveBug && entry.value == static_cast<int16_t>(hive::Bug::Ant)) {
      foundAntReserve = true;
      const auto ev = tapRectCenter(interactions, entry.rect);
      CHECK(ev.action == hiveui::ActionReserveBug && ev.value == static_cast<int16_t>(hive::Bug::Ant));
    }
  }
  CHECK(foundRules);
  CHECK(foundPanL);
  CHECK(foundPanR);
  CHECK(foundAntReserve);

  // Forced pass enables PASS button.
  FakeTarget passTarget;
  toybox::Interactions passInter;
  bm.forcedPass = true;
  bm.hasInspected = false;
  {
    toybox::Frame frame(passTarget, dc, noIn, passInter);
    toybox::Screen screen(frame);
    hiveui::buildBoard(screen, bm);
  }
  CHECK(!passInter.overflowed());
  CHECK(hasTextContaining(passTarget, "TAP PASS"));
  bool foundPass = false;
  for (size_t i = 0; i < passInter.count(); ++i) {
    if (passInter.data()[i].action == hiveui::ActionPass) foundPass = true;
  }
  CHECK(foundPass);
}

void testResultAndHowToScreens() {
  for (const fui::DeviceContext dc : {portraitDevice(480, 800), portraitDevice(552, 768)}) {
    fui::InputSnapshot noIn{};

    // Result screen.
    FakeTarget resTarget;
    toybox::Interactions resInter;
    hiveui::ResultModel rm;
    hive::reset(rm.game);
    rm.game.winner = hive::kWhite;
    rm.seat = hive::kWhite;
    rm.game.ply = 27;
    {
      toybox::Frame frame(resTarget, dc, noIn, resInter);
      toybox::Screen screen(frame);
      hiveui::buildResult(screen, rm);
    }
    CHECK(!resInter.overflowed());
    CHECK(allTextsAscii(resTarget));
    CHECK(hasTextContaining(resTarget, "YOU WIN"));
    CHECK(hasTextContaining(resTarget, "PLAY AGAIN"));
    CHECK(hasTextContaining(resTarget, "DONE"));

    // All 5 HOW TO PLAY pages.
    for (int page = 0; page < hiveui::kHowToPages; ++page) {
      FakeTarget htTarget;
      toybox::Interactions htInter;
      hiveui::HowToModel hm{page, page == 4};
      {
        toybox::Frame frame(htTarget, dc, noIn, htInter);
        toybox::Screen screen(frame);
        hiveui::buildHowTo(screen, hm);
      }
      CHECK(!htInter.overflowed());
      CHECK(allTextsAscii(htTarget));
      CHECK(htTarget.bitmapCount > 0);
    }
  }
}

}  // namespace

int main() {
  testHexGeometryRoundTrip();
  testMenuAndSettingsScreens();
  testBoardScreenControlsAndBadges();
  testResultAndHowToScreens();
  std::printf("test_hivescreens: %d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}
