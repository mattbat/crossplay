// Host tests for AzulScreens: layout, hit-testing, chrome clearance, and
// interaction routing across all screens in Landscape 800x480.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/apps_local/azul/AzulCore.h"
#include "../../src/apps_local/azul/AzulIcons.h"
#include "../../src/apps_local/azul/AzulScreens.h"
#include "../../src/apps_local/ui/ToyboxScreen.h"

namespace {

namespace fui = freeink::ui;

int checksRun = 0;
int checksFailed = 0;

void check(const bool condition, const char* what, const int line) {
  checksRun++;
  if (condition) return;
  checksFailed++;
  std::printf("FAIL test_azulscreens.cpp:%d  %s\n", line, what);
}

#define CHECK(expr) check((expr), #expr, __LINE__)

class FakeTarget final : public fui::DrawTarget {
 public:
  struct TextRun {
    fui::Rect rect;
    std::string text;
  };
  std::vector<TextRun> texts;
  int fills = 0;
  int strokes = 0;
  int bitmaps = 0;

  fui::Size measureText(const fui::FontId, const char* text, const fui::TextStyle) const override {
    const int16_t w = static_cast<int16_t>((text ? std::strlen(text) : 0) * 10);
    return fui::Size{w, 20};
  }
  int16_t lineHeight(const fui::FontId) const override { return 20; }
  void fill(fui::Rect, fui::Paint, uint8_t = 0, uint8_t = 0xFF) override { fills++; }
  void stroke(fui::Rect, fui::Paint, uint8_t, uint8_t = 0, uint8_t = 0xFF) override { strokes++; }
  void line(fui::Point, fui::Point, uint8_t, fui::Paint) override {}
  void triangle(fui::Point, fui::Point, fui::Point, fui::Paint) override {}
  void text(fui::Rect rect, const char* str, fui::TextStyle) override {
    if (str) texts.push_back(TextRun{rect, str});
  }
  void bitmap(fui::Rect, fui::BitmapRef, fui::BitmapMode, fui::Paint = {},
              fui::Rotation = fui::Rotation::None) override {
    bitmaps++;
  }

  bool hasText(const char* needle) const {
    for (const auto& t : texts) {
      if (t.text.find(needle) != std::string::npos) return true;
    }
    return false;
  }
};

fui::DeviceContext landscapeDevice() {
  fui::DeviceContext ctx;
  ctx.width = 800;
  ctx.height = 480;
  ctx.hasTouch = true;
  ctx.safeArea = fui::Insets{0, 0, 0, 0};
  return ctx;
}

const fui::ThemeTokens& azulTokens() {
  static const fui::ThemeTokens t = [] {
    fui::ThemeTokens tok = toybox::themeTokens();
    tok.headerHeight = azului::kHeaderBand;
    return tok;
  }();
  return t;
}

fui::ActionEvent routeTap(toybox::Interactions& interactions, const int16_t x, const int16_t y) {
  paintclock::notePainted();
  fui::InputSnapshot in;
  in.touchReleased = true;
  in.touchX = x;
  in.touchY = y;
  return interactions.route(in);
}

void testIconMetadata() {
  CHECK(icon_azul_32.w == 32);
  CHECK(icon_azul_32.h == 32);
  CHECK(icon_azul_32.opticalCenterY == 16);
  CHECK(icon_azul_32.bits != nullptr);
}

void testMenuScreen() {
  FakeTarget target;
  toybox::Interactions interactions;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, landscapeDevice(), noInput, interactions);
  toybox::Screen screen(frame, azulTokens());

  azului::MenuModel model;
  model.inProgress = true;
  model.resumeRound = 3;
  model.resumeMyScore = 24;
  model.resumeOppScore = 19;
  model.difficulty = azul::Difficulty::Hard;
  model.wins = 7;
  model.losses = 3;
  model.highScore = 82;
  model.ornamentLive = true;
  model.ornamentWall[0] = 0b10101;
  azului::buildMenu(screen, model);

  CHECK(!interactions.overflowed());
  CHECK(azului::menuRowCount(model) == 5);
  CHECK(target.hasText("AZUL"));
  CHECK(target.hasText("RESUME"));
  CHECK(target.hasText("NEW GAME"));
  CHECK(target.hasText("PLAY NEARBY"));
  CHECK(target.hasText("HOW TO PLAY"));
  CHECK(target.hasText("HARD"));
  CHECK(target.bitmaps >= 1);  // nearby mark icon drawn

  // Verify every menu row is tappable and routes to the right MenuRow value.
  int hitRows = 0;
  for (int i = 0; i < 5; ++i) {
    const int16_t y = static_cast<int16_t>(145 + i * 66);
    const fui::ActionEvent ev = routeTap(interactions, 120, y);
    if (ev.action == azului::ActionMenuRow && ev.value == i) hitRows++;
  }
  CHECK(hitRows == 5);
}

void testBoardAndHitTesting() {
  azul::Game g{};
  azul::newGame(g, 1337u, 0);
  // Draft once from factory 0 so center has tiles (unless all 4 were equal).
  const uint8_t m0 = g.factories[0][0];
  CHECK(azul::applyMove(g, azul::Move{0, m0, 0}));

  FakeTarget target;
  toybox::Interactions interactions;
  const fui::InputSnapshot noInput{};
  toybox::Frame frame(target, landscapeDevice(), noInput, interactions);
  toybox::Screen screen(frame, azulTokens());

  azului::BoardModel model;
  model.game = &g;
  model.seat = 0;
  model.canAct = true;
  model.hasSelection = true;
  model.selectedSrc = 1;
  model.selectedMotif = g.factories[1][0];
  azului::BoardLayout layout;
  azului::buildBoard(screen, model, layout);

  CHECK(!interactions.overflowed());
  CHECK(target.hasText("CENTER POOL"));
  CHECK(target.hasText("FLOOR LINE"));

  // Every body rect must clear chromeBelow(kHeaderBand).
  const int16_t chromeBottom = static_cast<int16_t>(toybox::chromeBelow(azului::kHeaderBand));
  for (int f = 0; f < azul::kFactoryCount; ++f) {
    CHECK(layout.factoryDish[f].y >= chromeBottom);
  }
  CHECK(layout.centerBox.y >= chromeBottom);
  CHECK(layout.floorBox.y >= chromeBottom);
  CHECK(layout.floorBox.bottom() <= 480);
  CHECK(layout.wallGrid.right() <= 800);

  // Hit-test factory 1 slot 0.
  const fui::Rect f1s0 = layout.factorySlot[1][0];
  const azului::BoardHit hFactory = layout.hitTest(f1s0.x + f1s0.width / 2, f1s0.y + f1s0.height / 2);
  CHECK(hFactory.kind == azului::BoardHit::Kind::FactoryTile);
  CHECK(hFactory.src == 1);
  CHECK(hFactory.motif == g.factories[1][0]);

  // Empty factory 0 must NOT hit as a tile.
  const fui::Rect f0 = layout.factoryDish[0];
  const azului::BoardHit hEmptyF = layout.hitTest(f0.x + f0.width / 2, f0.y + f0.height / 2);
  CHECK(hEmptyF.kind == azului::BoardHit::Kind::None);

  // Hit-test every active center motif pile.
  for (int m = 0; m < azul::kMotifCount; ++m) {
    if (!layout.centerPilePresent[m]) continue;
    const fui::Rect pr = layout.centerPile[m];
    const azului::BoardHit hc = layout.hitTest(pr.x + pr.width / 2, pr.y + pr.height / 2);
    CHECK(hc.kind == azului::BoardHit::Kind::CenterMotif);
    CHECK(hc.src == azul::kSourceCenter);
    CHECK(hc.motif == static_cast<uint8_t>(m));
  }

  // Hit-test all 5 pattern lines.
  for (int r = 0; r < azul::kPatternLines; ++r) {
    const fui::Rect pl = layout.patternLine[r];
    const azului::BoardHit hp = layout.hitTest(pl.x + pl.width / 2, pl.y + pl.height / 2);
    CHECK(hp.kind == azului::BoardHit::Kind::PatternLine);
    CHECK(hp.dest == static_cast<uint8_t>(r));
  }

  // Hit-test Floor Line.
  const azului::BoardHit hf =
      layout.hitTest(layout.floorBox.x + layout.floorBox.width / 2, layout.floorBox.y + layout.floorBox.height / 2);
  CHECK(hf.kind == azului::BoardHit::Kind::FloorLine);
  CHECK(hf.dest == azul::kDestFloor);

  // Tapping inside header band does not hit the board, and hits header chips!
  CHECK(layout.hitTest(10, 10).kind == azului::BoardHit::Kind::None);
  const fui::ActionEvent helpEv = routeTap(interactions, 760, 28);
  CHECK(helpEv.action == azului::ActionOpenHowTo);
  const fui::ActionEvent oppEv = routeTap(interactions, 680, 28);
  CHECK(oppEv.action == azului::ActionToggleView);
}

void testRoundSummaryAndHowTo() {
  azul::Game g{};
  azul::newGame(g, 55u, 0);
  g.phase = static_cast<uint8_t>(azul::Phase::RoundOver);
  g.players[0].score = 18;
  g.players[0].lastRoundWallPts = 9;
  g.players[0].lastRoundFloorPen = 1;
  g.players[1].score = 14;

  // RoundOver summary
  {
    FakeTarget target;
    toybox::Interactions interactions;
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(target, landscapeDevice(), noInput, interactions);
    toybox::Screen screen(frame, azulTokens());

    azului::RoundSummaryModel m;
    m.game = &g;
    m.seat = 0;
    m.isGameOver = false;
    azului::buildRoundSummary(screen, m);
    CHECK(!interactions.overflowed());
    CHECK(target.hasText("ROUND 1 SCORED"));
    CHECK(target.hasText("NEXT ROUND"));
    const fui::ActionEvent ev = routeTap(interactions, 400, 444);
    CHECK(ev.action == azului::ActionNextRound);
  }

  // GameOver summary
  {
    g.phase = static_cast<uint8_t>(azul::Phase::GameOver);
    g.winner = 0;
    FakeTarget target;
    toybox::Interactions interactions;
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(target, landscapeDevice(), noInput, interactions);
    toybox::Screen screen(frame, azulTokens());

    azului::RoundSummaryModel m;
    m.game = &g;
    m.seat = 0;
    m.isGameOver = true;
    azului::buildRoundSummary(screen, m);
    CHECK(!interactions.overflowed());
    CHECK(target.hasText("YOU WIN!"));
    CHECK(target.hasText("PLAY AGAIN"));
    CHECK(target.hasText("MENU"));
    CHECK(routeTap(interactions, 200, 444).action == azului::ActionBackToMenu);
    CHECK(routeTap(interactions, 600, 444).action == azului::ActionPlayAgain);
  }

  // All 5 HOW TO PLAY pages
  for (int p = 0; p < azului::kHowToPages; ++p) {
    FakeTarget target;
    toybox::Interactions interactions;
    const fui::InputSnapshot noInput{};
    toybox::Frame frame(target, landscapeDevice(), noInput, interactions);
    toybox::Screen screen(frame, azulTokens());

    azului::HowToModel hm;
    hm.page = p;
    azului::buildHowTo(screen, hm);
    CHECK(!interactions.overflowed());
    CHECK(target.hasText("HOW TO PLAY"));

    const fui::ActionEvent prevEv = routeTap(interactions, 80, 446);
    const fui::ActionEvent nextEv = routeTap(interactions, 720, 446);
    if (p == 0) {
      CHECK(prevEv.action == fui::NO_ACTION);
    } else {
      CHECK(prevEv.action == azului::ActionHowToPrev);
    }
    CHECK(nextEv.action == azului::ActionHowToNext);
  }
}

}  // namespace

int main() {
  testIconMetadata();
  testMenuScreen();
  testBoardAndHitTesting();
  testRoundSummaryAndHowTo();

  std::printf("%d checks, %d failed\n", checksRun, checksFailed);
  return checksFailed == 0 ? 0 : 1;
}
