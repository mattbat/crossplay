#include "HiveScreens.h"

#include <cmath>
#include <cstdio>

#include "../link/LinkScreens.h"
#include "HiveIcons.h"

namespace hiveui {

namespace {

constexpr int kVerts = 6;
constexpr int16_t kStatusHeight = 46;
constexpr int16_t kPanBarHeight = 44;
constexpr int16_t kTrayHeight = 104;

int16_t hexHalfHeight(const int16_t a) { return static_cast<int16_t>((a * 1732 + 500) / 1000); }

void hexVertices(const int16_t cx, const int16_t cy, const int16_t a, const int16_t h, fui::Point out[kVerts]) {
  out[0] = fui::Point{static_cast<int16_t>(cx + 2 * a), cy};
  out[1] = fui::Point{static_cast<int16_t>(cx + a), static_cast<int16_t>(cy + h)};
  out[2] = fui::Point{static_cast<int16_t>(cx - a), static_cast<int16_t>(cy + h)};
  out[3] = fui::Point{static_cast<int16_t>(cx - 2 * a), cy};
  out[4] = fui::Point{static_cast<int16_t>(cx - a), static_cast<int16_t>(cy - h)};
  out[5] = fui::Point{static_cast<int16_t>(cx + a), static_cast<int16_t>(cy - h)};
}

void fillHex(toybox::Screen& screen, const fui::Point v[kVerts], const fui::Paint& paint) {
  for (int i = 1; i + 1 < kVerts; ++i) {
    screen.target().triangle(v[0], v[i], v[i + 1], paint);
  }
}

void outlineHex(toybox::Screen& screen, const fui::Point v[kVerts], const uint8_t weight, const fui::Paint& paint) {
  for (int i = 0; i < kVerts; ++i) {
    screen.target().line(v[i], v[(i + 1) % kVerts], weight, paint);
  }
}

void dashedHex(toybox::Screen& screen, const fui::Point v[kVerts], const uint8_t weight) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  for (int i = 0; i < kVerts; ++i) {
    const fui::Point p0 = v[i];
    const fui::Point p1 = v[(i + 1) % kVerts];
    // Draw two crisp dashes along each hex edge (0.12..0.42 and 0.58..0.88).
    auto lerp = [](const fui::Point a, const fui::Point b, const int num, const int den) -> fui::Point {
      return fui::Point{static_cast<int16_t>(a.x + (b.x - a.x) * num / den),
                        static_cast<int16_t>(a.y + (b.y - a.y) * num / den)};
    };
    screen.target().line(lerp(p0, p1, 1, 8), lerp(p0, p1, 3, 8), weight, ink);
    screen.target().line(lerp(p0, p1, 5, 8), lerp(p0, p1, 7, 8), weight, ink);
  }
}

bool hexInsideViewport(const fui::Rect& vp, const int16_t cx, const int16_t cy, const int16_t a, const int16_t h) {
  const int16_t pad = 2;
  return (cx - 2 * a) >= (vp.x + pad) && (cx + 2 * a) <= (vp.right() - pad) &&
         (cy - h) >= (vp.y + pad) && (cy + h) <= (vp.bottom() - pad);
}

// Draws one Hive tile at (cx, cy):
// - Black piece: inset solid Black hex over a white knockout seam, white bug icon.
// - White piece: solid Black outer hex with an inset White inner hex (4px heavy
//   black wall), black bug icon.
void drawPieceHex(toybox::Screen& screen, const int16_t cx, const int16_t cy, const int16_t a, const int16_t h,
                  const uint8_t color, const hive::Bug bug, const bool miniature) {
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);
  const fui::Paint white = fui::Paint::solid(fui::Color::White);

  fui::Point outer[kVerts];
  hexVertices(cx, cy, a, h, outer);
  // Knockout underneath so adjacent seams and lines never bleed through.
  fillHex(screen, outer, white);

  if (color == hive::kBlack) {
    // 1px inset so neighboring Black hexes keep a razor-sharp white seam.
    const int16_t ia = a > 3 ? static_cast<int16_t>(a - 1) : a;
    const int16_t ih = h > 3 ? static_cast<int16_t>(h - 1) : h;
    fui::Point inner[kVerts];
    hexVertices(cx, cy, ia, ih, inner);
    fillHex(screen, inner, black);
  } else {
    // Heavy 4px black border on full-size tiles, scaled down on miniatures.
    const int16_t wall = miniature ? (a >= 8 ? 2 : 1) : (a >= 13 ? 4 : 3);
    const int16_t ia = a > wall + 1 ? static_cast<int16_t>(a - wall) : 1;
    const int16_t ih = h > wall + 1 ? static_cast<int16_t>(h - wall) : 1;
    fui::Point outerRim[kVerts];
    hexVertices(cx, cy, static_cast<int16_t>(a > 3 ? a - 1 : a), static_cast<int16_t>(h > 3 ? h - 1 : h), outerRim);
    fillHex(screen, outerRim, black);
    fui::Point inner[kVerts];
    hexVertices(cx, cy, ia, ih, inner);
    fillHex(screen, inner, white);
  }

  if (miniature) {
    if (bug == hive::Bug::Queen && a >= 5) {
      // Mark Queen with a crisp dot in the miniature ornament.
      toybox::disc(screen, cx, cy, static_cast<int16_t>(a >= 9 ? 3 : 2),
                   color == hive::kBlack ? fui::Color::White : fui::Color::Black);
    }
    return;
  }

  // Draw the bug silhouette icon centered inside the hex.
  const fui::Paint iconInk = color == hive::kBlack ? white : black;
  const int16_t iconSize = a >= 15 ? 24 : (a >= 12 ? 20 : 18);
  const fui::Rect iconBox =
      fui::makeRect(static_cast<int16_t>(cx - iconSize / 2), static_cast<int16_t>(cy - iconSize / 2), iconSize,
                    iconSize);
  screen.target().bitmap(iconBox, fui::bitmapFromIcon(hiveicons::bugIcon(bug)), fui::BitmapMode::Contain, iconInk);
}

// High-contrast badge (e.g. "x2", "x3", or "WQ") placed at a hex corner.
void drawBadge(toybox::Screen& screen, const int16_t x, const int16_t y, const char* label, const bool inverted) {
  const int16_t w = static_cast<int16_t>(label[2] != '\0' ? 28 : 22);
  const int16_t h = 16;
  const fui::Rect box = fui::makeRect(x, y, w, h);
  screen.target().fill(box, fui::Paint::solid(inverted ? fui::Color::Black : fui::Color::White));
  screen.target().stroke(box, fui::Paint::solid(inverted ? fui::Color::White : fui::Color::Black), toybox::kHairline);

  fui::TextStyle style;
  style.font = toybox::kTileFont;
  style.align = fui::TextAlign::Center;
  style.color = inverted ? fui::Color::White : fui::Color::Black;
  screen.target().text(toybox::inkCentred(box, toybox::kTileCut), label, style);
}

void drawChrome(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr,
                const char* trailingLabel = nullptr, const fui::ActionId trailingAction = fui::NO_ACTION) {
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  header.subtitleText = fui::TextStyle{};
  header.subtitleText.font = toybox::kUiFont;
  header.subtitleText.color = fui::Color::White;
  header.subtitleText.align = fui::TextAlign::Right;
  if (trailingLabel != nullptr && trailingAction != fui::NO_ACTION) {
    header.trailingLabel = trailingLabel;
    header.trailingAction = trailingAction;
    header.trailingStyles = toybox::bandOutlineStyles();
    header.trailingText = fui::TextStyle{};
    header.trailingText.font = toybox::kTileFont;
    header.trailingText.color = fui::Color::White;
    header.trailingText.align = fui::TextAlign::Center;
  }
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter * 2, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

void drawMiniColorChip(toybox::Screen& screen, const int16_t cx, const int16_t cy, const uint8_t color) {
  fui::Point v[kVerts];
  hexVertices(cx, cy, 7, 12, v);
  if (color == hive::kBlack) {
    fillHex(screen, v, fui::Paint::solid(fui::Color::Black));
  } else {
    fillHex(screen, v, fui::Paint::solid(fui::Color::White));
    outlineHex(screen, v, 3, fui::Paint::solid(fui::Color::Black));
  }
}

void drawHivePieces(toybox::Screen& screen, const HexLayout& layout, const hive::Game& game, const bool miniature,
                    const bool showLastMove) {
  // Collect unique occupied hexes and draw their top pieces.
  hive::HexCoord visited[hive::kPieceCount];
  int visitedCount = 0;

  for (uint8_t id = 0; id < hive::kPieceCount; ++id) {
    const hive::PiecePos& p = game.pieces[id];
    if (p.level < 0) continue;
    bool seen = false;
    for (int i = 0; i < visitedCount; ++i) {
      if (visited[i].q == p.q && visited[i].r == p.r) {
        seen = true;
        break;
      }
    }
    if (seen) continue;
    visited[visitedCount++] = hive::HexCoord{p.q, p.r};

    int16_t cx = 0;
    int16_t cy = 0;
    hexCentre(layout, p.q, p.r, cx, cy);
    if (!hexInsideViewport(layout.viewport, cx, cy, layout.a, layout.h)) continue;

    hive::StackInfo st;
    hive::stackAt(game, p.q, p.r, st);
    const uint8_t top = st.topPiece();
    if (top == hive::kNoPiece) continue;
    drawPieceHex(screen, cx, cy, layout.a, layout.h, hive::pieceColor(top), hive::pieceBug(top), miniature);
  }

  if (miniature) return;

  // Separate pass for last-move mark and stack badges so adjacent tiles never
  // overdraw them.
  if (showLastMove && game.lastPiece != hive::kNoPiece && game.lastWasPlace != hive::kMovePass) {
    int16_t cx = 0;
    int16_t cy = 0;
    hexCentre(layout, game.lastToQ, game.lastToR, cx, cy);
    if (hexInsideViewport(layout.viewport, cx, cy, layout.a, layout.h)) {
      const uint8_t top = hive::topPieceAt(game, game.lastToQ, game.lastToR);
      const bool blackTop = (top != hive::kNoPiece && hive::pieceColor(top) == hive::kBlack);
      // Small corner pip on top vertex to show which bug just moved/arrived.
      toybox::disc(screen, cx, static_cast<int16_t>(cy - layout.h + 6), 3,
                   blackTop ? fui::Color::White : fui::Color::Black);
    }
  }

  for (int i = 0; i < visitedCount; ++i) {
    hive::StackInfo st;
    hive::stackAt(game, visited[i].q, visited[i].r, st);
    if (st.height < 2) continue;

    int16_t cx = 0;
    int16_t cy = 0;
    hexCentre(layout, visited[i].q, visited[i].r, cx, cy);
    if (!hexInsideViewport(layout.viewport, cx, cy, layout.a, layout.h)) continue;

    const bool blackTop = hive::pieceColor(st.topPiece()) == hive::kBlack;
    char badge[16];
    std::snprintf(badge, sizeof(badge), "x%u", static_cast<unsigned>(st.height));
    drawBadge(screen, static_cast<int16_t>(cx + layout.a - 6), static_cast<int16_t>(cy - layout.h - 2), badge,
              !blackTop);

    uint8_t qColor = hive::kWhite;
    if (st.hasCoveredQueen(qColor)) {
      drawBadge(screen, static_cast<int16_t>(cx - layout.a - 14), static_cast<int16_t>(cy + layout.h - 14),
                qColor == hive::kWhite ? "WQ" : "BQ", qColor == hive::kBlack);
    }
  }
}

void drawTextLine(toybox::Screen& screen, const fui::Rect& box, const char* text, const fui::FontId font,
                  const toybox::CutMetrics& cut, const fui::TextAlign align,
                  const fui::Color color = fui::Color::Black) {
  fui::TextStyle st;
  st.font = font;
  st.align = align;
  st.color = color;
  screen.target().text(toybox::inkCentred(box, cut), text, st);
}

void drawPanButton(toybox::Screen& screen, const fui::Rect& box, const char* label, const fui::ActionId action,
                   const bool enabled) {
  fui::ButtonProps btn;
  btn.label = label;
  btn.action = action;
  btn.enabled = enabled;
  btn.borderEdges = fui::EdgesAll;
  btn.styles = enabled ? toybox::rowStyles() : toybox::disabledStepperStyles();
  btn.text = fui::TextStyle{};
  btn.text.font = toybox::kTileFont;
  btn.text.align = fui::TextAlign::Center;
  screen.button(btn, box);
}

}  // namespace

fui::Rect boardViewportRect(const fui::DeviceContext& device) {
  const int16_t top = static_cast<int16_t>(toybox::kChromeHeight + 8 + kStatusHeight + 6);
  const int16_t bottomReserve = static_cast<int16_t>(kPanBarHeight + 8 + kTrayHeight + toybox::kMargin);
  const int16_t height = static_cast<int16_t>(device.height - top - bottomReserve);
  return fui::makeRect(toybox::kMargin, top, static_cast<int16_t>(device.width - 2 * toybox::kMargin),
                       height > 120 ? height : 120);
}

fui::Rect resultViewportRect(const fui::DeviceContext& device) {
  const int16_t top = static_cast<int16_t>(toybox::kChromeHeight + toybox::kGutter);
  const int16_t bottomReserve = static_cast<int16_t>(toybox::kPillHeight + toybox::kMargin + toybox::kGutter);
  const int16_t height = static_cast<int16_t>(device.height - top - bottomReserve);
  return fui::makeRect(toybox::kMargin, top, static_cast<int16_t>(device.width - 2 * toybox::kMargin),
                       height > 120 ? height : 120);
}

HexLayout computeHexLayout(const fui::Rect& viewport, const hive::PiecePos pieces[hive::kPieceCount], const int panCol,
                           const int panRow, const bool includeHalo, const int16_t minA, const int16_t maxA) {
  HexLayout out;
  out.viewport = viewport;

  // Measure the placed hive in normalized unit coordinates (cx/a = 3*q, cy/h = 2*r + q).
  int placed = 0;
  int minUx = 0, maxUx = 0;
  int minUy = 0, maxUy = 0;
  for (int i = 0; i < hive::kPieceCount; ++i) {
    if (pieces[i].level < 0) continue;
    const int ux = 3 * static_cast<int>(pieces[i].q);
    const int uy = 2 * static_cast<int>(pieces[i].r) + static_cast<int>(pieces[i].q);
    if (placed == 0) {
      minUx = maxUx = ux;
      minUy = maxUy = uy;
    } else {
      if (ux < minUx) minUx = ux;
      if (ux > maxUx) maxUx = ux;
      if (uy < minUy) minUy = uy;
      if (uy > maxUy) maxUy = uy;
    }
    ++placed;
  }

  // Add 1-hex halo around the placed pieces so adjacent legal destinations are
  // visible without panning.
  const int haloX = includeHalo ? 3 : 0;
  const int haloY = includeHalo ? 2 : 0;
  const int spanA = (maxUx - minUx) + 4 + 2 * haloX;  // total width in units of `a`
  const int spanH = (maxUy - minUy) + 2 + 2 * haloY;  // total height in units of `h`

  const int16_t usableW = static_cast<int16_t>(viewport.width - 12);
  const int16_t usableH = static_cast<int16_t>(viewport.height - 12);

  int16_t chosenA = minA;
  bool fitsAtMin = false;
  for (int16_t cand = maxA; cand >= minA; --cand) {
    const int16_t candH = hexHalfHeight(cand);
    if (spanA * cand <= usableW && spanH * candH <= usableH) {
      chosenA = cand;
      fitsAtMin = true;
      break;
    }
  }

  out.a = chosenA;
  out.h = hexHalfHeight(chosenA);
  out.pannedOrClipped = (!fitsAtMin) || panCol != 0 || panRow != 0;

  // Center the bounding box midpoint inside the viewport, then apply pan offset.
  const int midX = ((minUx + maxUx) * out.a) / 2;
  const int midY = ((minUy + maxUy) * out.h) / 2;
  const int vpMidX = viewport.x + viewport.width / 2;
  const int vpMidY = viewport.y + viewport.height / 2;
  out.cx0 = static_cast<int16_t>(vpMidX - midX - panCol * (3 * out.a));
  out.cy0 = static_cast<int16_t>(vpMidY - midY - panRow * (2 * out.h));
  return out;
}

void hexCentre(const HexLayout& layout, const int8_t q, const int8_t r, int16_t& cx, int16_t& cy) {
  cx = static_cast<int16_t>(layout.cx0 + 3 * layout.a * static_cast<int>(q));
  cy = static_cast<int16_t>(layout.cy0 + 2 * layout.h * static_cast<int>(r) + layout.h * static_cast<int>(q));
}

bool pixelToHex(const HexLayout& layout, const int x, const int y, int8_t& q, int8_t& r) {
  if (!layout.viewport.contains(static_cast<int16_t>(x), static_cast<int16_t>(y))) return false;
  if (layout.a <= 0 || layout.h <= 0) return false;

  const double px = static_cast<double>(x - layout.cx0);
  const double py = static_cast<double>(y - layout.cy0);
  const double fq = px / (3.0 * static_cast<double>(layout.a));
  const double fr = py / (2.0 * static_cast<double>(layout.h)) - fq / 2.0;
  const double fs = -fq - fr;

  double rq = std::floor(fq + 0.5);
  double rr = std::floor(fr + 0.5);
  double rs = std::floor(fs + 0.5);
  const double dq = std::fabs(rq - fq);
  const double dr = std::fabs(rr - fr);
  const double ds = std::fabs(rs - fs);
  if (dq > dr && dq > ds) {
    rq = -rr - rs;
  } else if (dr > ds) {
    rr = -rq - rs;
  }

  if (rq < -100.0 || rq > 100.0 || rr < -100.0 || rr > 100.0) return false;
  q = static_cast<int8_t>(rq);
  r = static_cast<int8_t>(rr);
  return true;
}

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  drawChrome(screen, "HIVE");

  fui::ListItem rows[static_cast<int>(MenuRow::Count)] = {};
  rows[static_cast<int>(MenuRow::Play)].label = model.inProgress ? "RESUME GAME" : "PLAY";
  rows[static_cast<int>(MenuRow::Play)].actionValue = static_cast<int16_t>(MenuRow::Play);
  rows[static_cast<int>(MenuRow::PlayNearby)].label = "PLAY NEARBY";
  rows[static_cast<int>(MenuRow::PlayNearby)].subtitle = model.nearbyName;
  rows[static_cast<int>(MenuRow::PlayNearby)].actionValue = static_cast<int16_t>(MenuRow::PlayNearby);
  rows[static_cast<int>(MenuRow::HowToPlay)].label = "HOW TO PLAY";
  rows[static_cast<int>(MenuRow::HowToPlay)].actionValue = static_cast<int16_t>(MenuRow::HowToPlay);
  rows[static_cast<int>(MenuRow::Settings)].label = "SETTINGS";
  rows[static_cast<int>(MenuRow::Settings)].actionValue = static_cast<int16_t>(MenuRow::Settings);

  const int selected = model.selected < 0 ? 0 : model.selected;
  const int count = static_cast<int>(MenuRow::Count);
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = static_cast<int16_t>(selected);
  list.action = ActionMenuRow;
  const int16_t listHeight =
      static_cast<int16_t>(count * toybox::kRowHeight + (count - 1) * toybox::kGutter / 2 + toybox::kGutter);
  const fui::Rect content = screen.contentRect();
  const fui::Rect listBand =
      fui::makeRect(content.x, static_cast<int16_t>(content.bottom() - listHeight), content.width, listHeight);
  screen.list(list, listHeight, fui::LayoutAnchor::Bottom);
  toybox::iconAtRowRight(screen, listBand, static_cast<int>(MenuRow::PlayNearby), 0, linkui::nearbyMark(),
                         selected == static_cast<int>(MenuRow::PlayNearby));

  // Top zone: W/L/D record line + Toybox bracketed ornament holding the live
  // or last-finished mini-hive silhouette.
  const int totalGames = model.wins + model.losses + model.draws;
  char recordBuf[48];
  if (totalGames > 0) {
    std::snprintf(recordBuf, sizeof(recordBuf), "%dW  %dL  %dD", model.wins, model.losses, model.draws);
  } else {
    std::snprintf(recordBuf, sizeof(recordBuf), "NO GAMES PLAYED YET");
  }
  const fui::Rect recordBox = fui::makeRect(content.x, content.y, content.width, 28);
  drawTextLine(screen, recordBox, recordBuf, toybox::kUiFont, toybox::kUiCut, fui::TextAlign::Left);

  char subBuf[32];
  if (model.inProgress) {
    std::snprintf(subBuf, sizeof(subBuf), "MOVE %d", model.moveNumber);
  } else if (model.hasHistory) {
    std::snprintf(subBuf, sizeof(subBuf), "%s",
                  model.lastResult == 1 ? "LAST: WON" : (model.lastResult == 2 ? "LAST: DRAW" : "LAST: LOST"));
  } else {
    std::snprintf(subBuf, sizeof(subBuf), "BASE 5 BUGS");
  }
  drawTextLine(screen, recordBox, subBuf, toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Right);

  // Rule divider under record line.
  const int16_t ruleY = static_cast<int16_t>(recordBox.bottom() + 8);
  screen.target().fill(fui::makeRect(content.x, ruleY, content.width, toybox::kRule),
                       fui::Paint::solid(fui::Color::Black));

  // Ornament bracket box fills the space between rule and menu list.
  const int16_t ornTop = static_cast<int16_t>(ruleY + toybox::kRule + 14);
  const int16_t ornBottom = static_cast<int16_t>(listBand.y - 16);
  const int16_t ornH = static_cast<int16_t>(ornBottom - ornTop);
  if (ornH > 60) {
    const fui::Rect ornBox = fui::makeRect(content.x, ornTop, content.width, ornH);
    toybox::bracket(screen, ornBox, 16, toybox::kRule);

    hive::Game picture;
    hive::reset(picture);
    bool hasAny = false;
    if (model.ornamentPieces != nullptr) {
      for (int i = 0; i < hive::kPieceCount; ++i) {
        picture.pieces[i] = model.ornamentPieces[i];
        if (picture.pieces[i].level >= 0) hasAny = true;
      }
    }
    if (!hasAny) {
      // Starter 3-hex hive silhouette on a fresh card.
      picture.pieces[hive::kWhiteQueen] = hive::PiecePos{0, 0, 0};
      picture.pieces[hive::kBlackQueen] = hive::PiecePos{1, 0, 0};
      picture.pieces[8] = hive::PiecePos{-1, 1, 0};   // White Ant
      picture.pieces[19] = hive::PiecePos{1, -1, 0};  // Black Ant
      picture.pieces[1] = hive::PiecePos{0, 1, 0};    // White Beetle
    }

    const fui::Rect innerVp =
        fui::makeRect(static_cast<int16_t>(ornBox.x + 12), static_cast<int16_t>(ornBox.y + 12),
                      static_cast<int16_t>(ornBox.width - 24), static_cast<int16_t>(ornBox.height - 24));
    const HexLayout miniLayout = computeHexLayout(innerVp, picture.pieces, 0, 0, false, 6, 15);
    drawHivePieces(screen, miniLayout, picture, true, false);
  }
}

void buildSettings(toybox::Screen& screen, const SettingsModel& model) {
  drawChrome(screen, "SETTINGS");

  fui::ListItem rows[static_cast<int>(SettingsRow::Count)] = {};
  rows[static_cast<int>(SettingsRow::Opponent)].label = "OPPONENT";
  rows[static_cast<int>(SettingsRow::Opponent)].value =
      model.opponent == hive::Opponent::Computer ? "COMPUTER" : "2 PLAYERS";
  rows[static_cast<int>(SettingsRow::Opponent)].actionValue = static_cast<int16_t>(SettingsRow::Opponent);

  rows[static_cast<int>(SettingsRow::Level)].label = "LEVEL";
  rows[static_cast<int>(SettingsRow::Level)].value =
      model.opponent == hive::Opponent::Computer ? hive::levelName(model.level) : "--";
  rows[static_cast<int>(SettingsRow::Level)].enabled = model.opponent == hive::Opponent::Computer;
  rows[static_cast<int>(SettingsRow::Level)].actionValue = static_cast<int16_t>(SettingsRow::Level);

  rows[static_cast<int>(SettingsRow::PlayAs)].label = "YOU PLAY";
  rows[static_cast<int>(SettingsRow::PlayAs)].value =
      model.opponent != hive::Opponent::Computer ? "--" : (model.playAs == hive::kWhite ? "WHITE" : "BLACK");
  rows[static_cast<int>(SettingsRow::PlayAs)].enabled = model.opponent == hive::Opponent::Computer;
  rows[static_cast<int>(SettingsRow::PlayAs)].actionValue = static_cast<int16_t>(SettingsRow::PlayAs);

  const int selected = model.selected < 0 ? 0 : model.selected;
  const int count = static_cast<int>(SettingsRow::Count);
  fui::ListProps list;
  list.items = rows;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = static_cast<int16_t>(selected);
  list.action = ActionSettingsRow;
  const int16_t listHeight =
      static_cast<int16_t>(count * toybox::kRowHeight + (count - 1) * toybox::kGutter / 2 + toybox::kGutter);
  screen.list(list, listHeight, fui::LayoutAnchor::Top);
}

void buildBoard(toybox::Screen& screen, const BoardModel& model) {
  drawChrome(screen, "HIVE", nullptr, "RULES", ActionHowTo);

  const fui::DeviceContext& device = screen.device();
  const fui::Rect viewport = boardViewportRect(device);
  const HexLayout layout =
      computeHexLayout(viewport, model.game.pieces, model.panCol, model.panRow, true, kBoardMinHexA, kBoardMaxHexA);

  // 1. Top status strip: opponent face (in Link mode), active turn / stack info,
  //    and Queen surround counters (W:x/6 B:y/6).
  fui::Rect statusBand = fui::makeRect(toybox::kMargin, static_cast<int16_t>(toybox::kChromeHeight + 8),
                                       static_cast<int16_t>(device.width - 2 * toybox::kMargin), kStatusHeight);
  if (model.opponentName != nullptr && model.opponentName[0] != '\0') {
    statusBand = linkui::withOpponentFace(screen, statusBand, model.opponentName);
  }
  screen.target().stroke(statusBand, fui::Paint::solid(fui::Color::Black), toybox::kHairline);

  // Active player color hex mark at left of status box.
  drawMiniColorChip(screen, static_cast<int16_t>(statusBand.x + 18),
                    static_cast<int16_t>(statusBand.y + statusBand.height / 2), model.game.toMove);

  // Queen surround counters at right of status box.
  char qBuf[36];
  std::snprintf(qBuf, sizeof(qBuf), "W:%d/6 B:%d/6", hive::queenNeighbors(model.game, hive::kWhite),
                hive::queenNeighbors(model.game, hive::kBlack));
  const int16_t qWidth = 104;
  const fui::Rect qBox = fui::makeRect(static_cast<int16_t>(statusBand.right() - qWidth - 8), statusBand.y, qWidth,
                                       statusBand.height);
  drawTextLine(screen, qBox, qBuf, toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Right);

  // Main status text between color chip and Queen counter.
  char statusMsg[48];
  if (model.hasInspected) {
    hive::StackInfo st;
    hive::stackAt(model.game, model.inspected.q, model.inspected.r, st);
    if (st.height >= 2) {
      int pos = std::snprintf(statusMsg, sizeof(statusMsg), "STACK:");
      for (int k = static_cast<int>(st.height) - 1; k >= 0 && pos < static_cast<int>(sizeof(statusMsg)) - 5; --k) {
        const uint8_t pid = st.pieces[k];
        pos += std::snprintf(statusMsg + pos, sizeof(statusMsg) - static_cast<size_t>(pos), " %c%c",
                             hive::pieceColor(pid) == hive::kWhite ? 'W' : 'B',
                             hive::bugLetter(hive::pieceBug(pid)));
      }
    } else {
      std::snprintf(statusMsg, sizeof(statusMsg), "EMPTY STACK");
    }
  } else if (model.thinking) {
    std::snprintf(statusMsg, sizeof(statusMsg), "THINKING...");
  } else if (model.forcedPass && model.yourTurn) {
    std::snprintf(statusMsg, sizeof(statusMsg), "NO MOVES - TAP PASS");
  } else if (model.hasAimed && model.yourTurn) {
    std::snprintf(statusMsg, sizeof(statusMsg), "TAP AGAIN TO CONFIRM");
  } else if (model.yourTurn && hive::mustPlaceQueen(model.game, model.game.toMove)) {
    std::snprintf(statusMsg, sizeof(statusMsg), "MUST PLACE QUEEN!");
  } else if (model.sharedDevice) {
    std::snprintf(statusMsg, sizeof(statusMsg), "%s TO MOVE",
                  model.game.toMove == hive::kWhite ? "WHITE" : "BLACK");
  } else if (model.yourTurn) {
    std::snprintf(statusMsg, sizeof(statusMsg), "YOUR MOVE (%s)",
                  model.seat == hive::kWhite ? "WHITE" : "BLACK");
  } else if (model.shortOpponent != nullptr && model.shortOpponent[0] != '\0') {
    std::snprintf(statusMsg, sizeof(statusMsg), "%s'S MOVE", model.shortOpponent);
  } else {
    std::snprintf(statusMsg, sizeof(statusMsg), "THEIR MOVE");
  }

  const int16_t msgLeft = static_cast<int16_t>(statusBand.x + 38);
  const int16_t msgWidth = static_cast<int16_t>(qBox.x - msgLeft - 4);
  if (msgWidth > 20) {
    drawTextLine(screen, fui::makeRect(msgLeft, statusBand.y, msgWidth, statusBand.height), statusMsg,
                 toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Left);
  }

  // 2. Main Hive viewport frame.
  screen.target().stroke(viewport, fui::Paint::solid(fui::Color::Black), toybox::kHairline);

  // Draw all placed pieces (and stack/last-move badges).
  drawHivePieces(screen, layout, model.game, false, true);

  // Empty board prompt before turn 1.
  if (hive::placedCount(model.game) == 0 && model.legalDestCount == 0) {
    int16_t cx = 0;
    int16_t cy = 0;
    hexCentre(layout, 0, 0, cx, cy);
    fui::Point v[kVerts];
    hexVertices(cx, cy, layout.a, layout.h, v);
    dashedHex(screen, v, 2);
    drawTextLine(screen, fui::makeRect(viewport.x, static_cast<int16_t>(cy + layout.h + 12), viewport.width, 24),
                 "PICK A BUG BELOW TO PLACE", toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Center);
  }

  // Separate pass: selected board piece highlight (bold outer hex + corner brackets).
  if (model.selectedBoardPiece != hive::kNoPiece) {
    const hive::PiecePos& sp = model.game.pieces[model.selectedBoardPiece];
    if (sp.level >= 0) {
      int16_t cx = 0;
      int16_t cy = 0;
      hexCentre(layout, sp.q, sp.r, cx, cy);
      if (hexInsideViewport(viewport, cx, cy, layout.a, layout.h)) {
        const fui::Rect b = fui::makeRect(static_cast<int16_t>(cx - 2 * layout.a - 2),
                                          static_cast<int16_t>(cy - layout.h - 2),
                                          static_cast<int16_t>(4 * layout.a + 4),
                                          static_cast<int16_t>(2 * layout.h + 4));
        toybox::bracket(screen, b, 10, 3);
      }
    }
  }

  // Separate pass: legal destination hexes (dashed hex + dot for empty, brackets for climb).
  for (int i = 0; i < model.legalDestCount; ++i) {
    const hive::HexCoord dest = model.legalDests[i];
    int16_t cx = 0;
    int16_t cy = 0;
    hexCentre(layout, dest.q, dest.r, cx, cy);
    if (!hexInsideViewport(viewport, cx, cy, layout.a, layout.h)) continue;

    const bool isAimed = model.hasAimed && model.aimed == dest;
    const bool occupied = hive::stackHeight(model.game, dest.q, dest.r) > 0;
    fui::Point v[kVerts];
    hexVertices(cx, cy, static_cast<int16_t>(layout.a - 1), static_cast<int16_t>(layout.h - 1), v);

    if (isAimed) {
      outlineHex(screen, v, 3, fui::Paint::solid(fui::Color::Black));
      toybox::ring(screen, cx, cy, 7, 3, fui::Color::Black, fui::Color::White);
    } else if (occupied) {
      // Climbing target (Beetle): corner brackets so the piece below stays visible.
      const fui::Rect b = fui::makeRect(static_cast<int16_t>(cx - layout.a - 4),
                                        static_cast<int16_t>(cy - layout.h + 2),
                                        static_cast<int16_t>(2 * layout.a + 8),
                                        static_cast<int16_t>(2 * layout.h - 4));
      toybox::bracket(screen, b, 8, 3);
    } else {
      dashedHex(screen, v, 2);
      toybox::disc(screen, cx, cy, static_cast<int16_t>(layout.a >= 14 ? 5 : 4), fui::Color::Black);
    }
  }

  // 3. Pan & Pass control strip.
  const int16_t panY = static_cast<int16_t>(viewport.bottom() + 6);
  const int16_t panBtnW = 46;
  const int16_t panGap = 6;
  int16_t px = toybox::kMargin;
  drawPanButton(screen, fui::makeRect(px, panY, panBtnW, kPanBarHeight), "<", ActionPanLeft, true);
  px = static_cast<int16_t>(px + panBtnW + panGap);
  drawPanButton(screen, fui::makeRect(px, panY, panBtnW, kPanBarHeight), "^", ActionPanUp, true);
  px = static_cast<int16_t>(px + panBtnW + panGap);
  drawPanButton(screen, fui::makeRect(px, panY, panBtnW, kPanBarHeight), "v", ActionPanDown, true);
  px = static_cast<int16_t>(px + panBtnW + panGap);
  drawPanButton(screen, fui::makeRect(px, panY, panBtnW, kPanBarHeight), ">", ActionPanRight, true);
  px = static_cast<int16_t>(px + panBtnW + panGap);
  drawPanButton(screen, fui::makeRect(px, panY, 72, kPanBarHeight), "CTR", ActionCenter,
                model.panCol != 0 || model.panRow != 0);

  // Forced PASS button at right of pan strip (solid black when forced, dimmed otherwise).
  const int16_t passW = static_cast<int16_t>(device.width - toybox::kMargin - (px + 72 + 12));
  const fui::Rect passRect = fui::makeRect(static_cast<int16_t>(device.width - toybox::kMargin - passW), panY,
                                           passW > 76 ? passW : 76, kPanBarHeight);
  fui::ButtonProps passBtn;
  passBtn.label = "PASS";
  passBtn.action = ActionPass;
  passBtn.enabled = model.forcedPass && model.yourTurn;
  passBtn.borderEdges = fui::EdgesAll;
  passBtn.styles = passBtn.enabled ? toybox::invertedStyles() : toybox::disabledStepperStyles();
  passBtn.text = fui::TextStyle{};
  passBtn.text.font = toybox::kTileFont;
  passBtn.text.align = fui::TextAlign::Center;
  screen.button(passBtn, passRect);

  // 4. Bottom Reserve Tray (5 bug buttons with remaining counts).
  const int16_t trayY = static_cast<int16_t>(panY + kPanBarHeight + 8);
  const uint8_t trayColor = model.sharedDevice ? model.game.toMove : model.seat;
  const uint8_t oppColor = hive::other(trayColor);
  const bool needQueen = model.yourTurn && hive::mustPlaceQueen(model.game, trayColor);

  // Tray caption row: which reserve + opponent remaining count.
  int oppRemaining = 0;
  for (int b = 0; b < 5; ++b) oppRemaining += hive::reserveCount(model.game, oppColor, static_cast<hive::Bug>(b));
  char leftCap[28];
  std::snprintf(leftCap, sizeof(leftCap), "%s RESERVE", trayColor == hive::kWhite ? "WHITE" : "BLACK");
  char rightCap[24];
  std::snprintf(rightCap, sizeof(rightCap), "%s HAND: %d", oppColor == hive::kWhite ? "W" : "B", oppRemaining);
  const fui::Rect capRect =
      fui::makeRect(toybox::kMargin, trayY, static_cast<int16_t>(device.width - 2 * toybox::kMargin), 20);
  drawTextLine(screen, capRect, leftCap, toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Left);
  drawTextLine(screen, capRect, rightCap, toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Right);

  const int16_t btnY = static_cast<int16_t>(trayY + 22);
  const int16_t btnH = static_cast<int16_t>(kTrayHeight - 22);
  const int16_t trayW = static_cast<int16_t>(device.width - 2 * toybox::kMargin);
  const int16_t gap = 6;
  const int16_t btnW = static_cast<int16_t>((trayW - 4 * gap) / 5);

  for (int b = 0; b < 5; ++b) {
    const hive::Bug bug = static_cast<hive::Bug>(b);
    const int rem = hive::reserveCount(model.game, trayColor, bug);
    const bool allowed = model.yourTurn && !model.thinking && rem > 0 && (!needQueen || bug == hive::Bug::Queen);
    const bool selected = (model.selectedReserveBug == b) && allowed;

    const fui::Rect box =
        fui::makeRect(static_cast<int16_t>(toybox::kMargin + b * (btnW + gap)), btnY, btnW, btnH);

    // Draw background & border.
    if (selected) {
      screen.target().fill(box, fui::Paint::solid(fui::Color::Black));
    } else if (!allowed) {
      screen.target().fill(box, fui::Paint::dither(fui::Color::LightGray));
      screen.target().stroke(box, fui::Paint::dither(fui::Color::DarkGray), toybox::kHairline);
    } else {
      screen.target().fill(box, fui::Paint::solid(fui::Color::White));
      const uint8_t bw = (needQueen && bug == hive::Bug::Queen) ? toybox::kFrame : toybox::kRule;
      screen.target().stroke(box, fui::Paint::solid(fui::Color::Black), bw);
    }

    // Bug silhouette icon.
    const fui::Color fg = selected ? fui::Color::White : fui::Color::Black;
    const fui::Rect iconR =
        fui::makeRect(static_cast<int16_t>(box.x + (box.width - 24) / 2), static_cast<int16_t>(box.y + 8), 24, 24);
    screen.target().bitmap(iconR, fui::bitmapFromIcon(hiveicons::bugIcon(bug)), fui::BitmapMode::Contain,
                           fui::Paint::solid(fg));

    // Short bug label + remaining count.
    char countText[16];
    std::snprintf(countText, sizeof(countText), "%c x%d", hive::bugLetter(bug), rem);
    drawTextLine(screen, fui::makeRect(box.x, static_cast<int16_t>(box.y + 36), box.width, 18), countText,
                 toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Center, fg);
    drawTextLine(screen, fui::makeRect(box.x, static_cast<int16_t>(box.y + 56), box.width, 18), hive::bugName(bug),
                 toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Center, fg);

    if (allowed) {
      screen.frame().hit(box, ActionReserveBug, static_cast<int16_t>(b));
    }
  }
}

void buildResult(toybox::Screen& screen, const ResultModel& model) {
  const char* headline = "DRAW";
  if (model.game.winner == hive::kWhite || model.game.winner == hive::kBlack) {
    if (model.sharedDevice) {
      headline = model.game.winner == hive::kWhite ? "WHITE WINS" : "BLACK WINS";
    } else {
      headline = (model.game.winner == model.seat) ? "YOU WIN" : "THEY WIN";
    }
  }
  char movesBuf[20];
  std::snprintf(movesBuf, sizeof(movesBuf), "MOVE %u", static_cast<unsigned>(model.game.ply));
  drawChrome(screen, headline, movesBuf);

  const fui::DeviceContext& device = screen.device();
  const fui::Rect viewport = resultViewportRect(device);
  screen.target().stroke(viewport, fui::Paint::solid(fui::Color::Black), toybox::kHairline);

  const HexLayout layout = computeHexLayout(viewport, model.game.pieces, 0, 0, false, 8, kBoardMaxHexA);
  drawHivePieces(screen, layout, model.game, false, false);

  // Highlight surrounded Queen(s) with bold corner brackets.
  for (uint8_t c = 0; c < 2; ++c) {
    if (hive::queenPlaced(model.game, c) && hive::queenNeighbors(model.game, c) == 6) {
      const hive::PiecePos& qp = model.game.pieces[hive::queenId(c)];
      int16_t cx = 0;
      int16_t cy = 0;
      hexCentre(layout, qp.q, qp.r, cx, cy);
      if (hexInsideViewport(viewport, cx, cy, layout.a, layout.h)) {
        const fui::Rect b = fui::makeRect(static_cast<int16_t>(cx - 2 * layout.a - 3),
                                          static_cast<int16_t>(cy - layout.h - 3),
                                          static_cast<int16_t>(4 * layout.a + 6),
                                          static_cast<int16_t>(2 * layout.h + 6));
        toybox::bracket(screen, b, 12, 4);
      }
    }
  }

  // Two bottom pills: PLAY AGAIN and DONE.
  const int16_t btnY = static_cast<int16_t>(device.height - toybox::kMargin - toybox::kPillHeight);
  const int16_t totalW = static_cast<int16_t>(device.width - 2 * toybox::kMargin);
  const int16_t halfW = static_cast<int16_t>((totalW - toybox::kGutter) / 2);

  fui::ButtonProps again;
  again.label = "PLAY AGAIN";
  again.action = ActionAgain;
  again.borderEdges = fui::EdgesNone;
  screen.button(again, fui::makeRect(toybox::kMargin, btnY, halfW, toybox::kPillHeight));

  fui::ButtonProps done;
  done.label = "DONE";
  done.action = ActionDone;
  done.borderEdges = fui::EdgesNone;
  screen.button(done, fui::makeRect(static_cast<int16_t>(toybox::kMargin + halfW + toybox::kGutter), btnY, halfW,
                                    toybox::kPillHeight));
}

void buildHowTo(toybox::Screen& screen, const HowToModel& model) {
  int page = model.page;
  if (page < 0) page = 0;
  if (page >= kHowToPages) page = kHowToPages - 1;

  char pageLabel[28];
  std::snprintf(pageLabel, sizeof(pageLabel), "%d/%d", page + 1, kHowToPages);
  drawChrome(screen, "HOW TO PLAY", pageLabel);

  const fui::Rect content = screen.contentRect();
  const int16_t navY = static_cast<int16_t>(content.bottom() - toybox::kPillHeight);
  const fui::Rect body =
      fui::makeRect(content.x, content.y, content.width, static_cast<int16_t>(navY - content.y - 16));

  auto heading = [&](const int16_t y, const char* text) {
    drawTextLine(screen, fui::makeRect(body.x, static_cast<int16_t>(body.y + y), body.width, 32), text,
                 toybox::kUiFont, toybox::kUiCut, fui::TextAlign::Center);
  };
  auto line = [&](const int16_t y, const char* text) {
    drawTextLine(screen, fui::makeRect(body.x, static_cast<int16_t>(body.y + y), body.width, 22), text,
                 toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Center);
  };

  switch (page) {
    case 0: {
      // Page 1: Goal & Setup + diagram of surrounded Queen.
      heading(4, "SURROUND THEIR QUEEN");
      const fui::Rect diag = fui::makeRect(body.x, static_cast<int16_t>(body.y + 48), body.width, 230);
      toybox::bracket(screen, diag, 14, toybox::kRule);

      const int16_t a = 15;
      const int16_t h = hexHalfHeight(a);
      const int16_t cx = static_cast<int16_t>(diag.x + diag.width / 2);
      const int16_t cy = static_cast<int16_t>(diag.y + diag.height / 2);
      drawPieceHex(screen, cx, cy, a, h, hive::kBlack, hive::Bug::Queen, false);
      const hive::Bug ringBugs[6] = {hive::Bug::Ant, hive::Bug::Beetle, hive::Bug::Grasshopper,
                                     hive::Bug::Spider, hive::Bug::Ant, hive::Bug::Grasshopper};
      const uint8_t ringColors[6] = {hive::kWhite, hive::kWhite, hive::kBlack,
                                     hive::kWhite, hive::kBlack, hive::kWhite};
      for (int d = 0; d < 6; ++d) {
        const int16_t nx = static_cast<int16_t>(cx + 3 * a * hive::kDirQ[d]);
        const int16_t ny = static_cast<int16_t>(cy + 2 * h * hive::kDirR[d] + h * hive::kDirQ[d]);
        drawPieceHex(screen, nx, ny, a, h, ringColors[d], ringBugs[d], false);
      }

      line(302, "EACH PLAYER HAS 11 BUGS:");
      line(328, "1 QUEEN, 2 BEETLES, 3 HOPPERS,");
      line(354, "2 SPIDERS, AND 3 SOLDIER ANTS.");
      line(396, "WHITE MOVES FIRST. THERE IS NO BOARD:");
      line(422, "THE BUGS THEMSELVES FORM THE HIVE.");
      line(464, "SURROUND THE ENEMY QUEEN ON ALL 6 SIDES");
      line(490, "(BY EITHER COLOR) TO WIN. BOTH = DRAW.");
      break;
    }

    case 1: {
      // Page 2: Placing & Queen by Turn 4.
      heading(4, "PLACING & QUEEN BY TURN 4");
      const fui::Rect diag = fui::makeRect(body.x, static_cast<int16_t>(body.y + 48), body.width, 220);
      toybox::bracket(screen, diag, 14, toybox::kRule);

      const int16_t a = 16;
      const int16_t h = hexHalfHeight(a);
      const int16_t cx = static_cast<int16_t>(diag.x + diag.width / 2);
      const int16_t cy = static_cast<int16_t>(diag.y + diag.height / 2);
      drawPieceHex(screen, static_cast<int16_t>(cx - 3 * a / 2), cy, a, h, hive::kWhite, hive::Bug::Queen, false);
      drawPieceHex(screen, static_cast<int16_t>(cx + 3 * a / 2), static_cast<int16_t>(cy + h), a, h, hive::kBlack,
                   hive::Bug::Ant, false);
      // Legal White drop hex to the left of White Queen.
      fui::Point okV[kVerts];
      hexVertices(static_cast<int16_t>(cx - 9 * a / 2), cy, a, h, okV);
      dashedHex(screen, okV, 2);
      toybox::disc(screen, static_cast<int16_t>(cx - 9 * a / 2), cy, 5, fui::Color::Black);
      drawTextLine(screen, fui::makeRect(static_cast<int16_t>(cx - 9 * a / 2 - 20), static_cast<int16_t>(cy + h + 4),
                                         40, 18),
                   "OK", toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Center);
      // Illegal shared neighbor touching both White and Black.
      fui::Point noV[kVerts];
      const int16_t noX = static_cast<int16_t>(cx - 3 * a / 2);
      const int16_t noY = static_cast<int16_t>(cy + 2 * h);
      hexVertices(noX, noY, a, h, noV);
      dashedHex(screen, noV, 1);
      screen.target().line(fui::Point{static_cast<int16_t>(noX - 8), static_cast<int16_t>(noY - 8)},
                           fui::Point{static_cast<int16_t>(noX + 8), static_cast<int16_t>(noY + 8)}, 3,
                           fui::Paint::solid(fui::Color::Black));
      screen.target().line(fui::Point{static_cast<int16_t>(noX + 8), static_cast<int16_t>(noY - 8)},
                           fui::Point{static_cast<int16_t>(noX - 8), static_cast<int16_t>(noY + 8)}, 3,
                           fui::Paint::solid(fui::Color::Black));

      line(292, "TURN 1: WHITE PLACES ANY BUG.");
      line(318, "TURN 2: BLACK PLACES NEXT TO WHITE.");
      line(356, "TURN 3+: NEW BUGS MUST TOUCH ONLY YOUR");
      line(382, "OWN COLOR -- NEVER AN ENEMY BUG.");
      line(420, "YOU MUST PLACE YOUR QUEEN BY TURN 4.");
      line(446, "NO BUG MAY MOVE UNTIL YOUR QUEEN IS OUT.");
      line(484, "NOTE: A STACK'S COLOR IS ITS TOP BUG!");
      break;
    }

    case 2: {
      // Page 3: One Hive & Freedom to Move (Gate Rule).
      heading(4, "ONE HIVE & GATE RULE");

      const int16_t halfW = static_cast<int16_t>((body.width - 12) / 2);
      const fui::Rect leftBox = fui::makeRect(body.x, static_cast<int16_t>(body.y + 46), halfW, 210);
      const fui::Rect rightBox =
          fui::makeRect(static_cast<int16_t>(body.x + halfW + 12), static_cast<int16_t>(body.y + 46), halfW, 210);
      toybox::bracket(screen, leftBox, 10, toybox::kRule);
      toybox::bracket(screen, rightBox, 10, toybox::kRule);

      // Left diagram: 3-in-a-row where middle bug is pinned (articulation point).
      const int16_t a = 13;
      const int16_t h = hexHalfHeight(a);
      const int16_t lcx = static_cast<int16_t>(leftBox.x + leftBox.width / 2);
      const int16_t lcy = static_cast<int16_t>(leftBox.y + 92);
      drawPieceHex(screen, static_cast<int16_t>(lcx - 3 * a), static_cast<int16_t>(lcy - h), a, h, hive::kWhite,
                   hive::Bug::Ant, false);
      drawPieceHex(screen, lcx, lcy, a, h, hive::kBlack, hive::Bug::Spider, false);
      drawPieceHex(screen, static_cast<int16_t>(lcx + 3 * a), static_cast<int16_t>(lcy + h), a, h, hive::kWhite,
                   hive::Bug::Queen, false);
      drawTextLine(screen, fui::makeRect(leftBox.x, static_cast<int16_t>(leftBox.bottom() - 32), leftBox.width, 22),
                   "MIDDLE PINNED", toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Center);

      // Right diagram: Narrow gate blocking a ground slide.
      const int16_t rcx = static_cast<int16_t>(rightBox.x + rightBox.width / 2);
      const int16_t rcy = static_cast<int16_t>(rightBox.y + 92);
      drawPieceHex(screen, rcx, static_cast<int16_t>(rcy - 2 * h), a, h, hive::kWhite, hive::Bug::Ant, false);
      drawPieceHex(screen, static_cast<int16_t>(rcx + 3 * a), static_cast<int16_t>(rcy - h), a, h, hive::kBlack,
                   hive::Bug::Beetle, false);
      drawPieceHex(screen, static_cast<int16_t>(rcx + 3 * a), static_cast<int16_t>(rcy + h), a, h, hive::kBlack,
                   hive::Bug::Spider, false);
      drawPieceHex(screen, rcx, static_cast<int16_t>(rcy + 2 * h), a, h, hive::kWhite, hive::Bug::Queen, false);
      fui::Point gateV[kVerts];
      hexVertices(rcx, rcy, a, h, gateV);
      dashedHex(screen, gateV, 2);
      drawTextLine(screen, fui::makeRect(rightBox.x, static_cast<int16_t>(rightBox.bottom() - 32), rightBox.width, 22),
                   "GATE BLOCKED", toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Center);

      line(282, "ONE HIVE RULE:");
      line(308, "YOU CANNOT MOVE A BUG IF LIFTING IT");
      line(334, "SPLITS THE HIVE INTO TWO SEPARATE PARTS.");
      line(376, "FREEDOM TO MOVE (GATE RULE):");
      line(402, "GROUND BUGS SLIDE PHYSICALLY. THEY CANNOT");
      line(428, "SQUEEZE BETWEEN TWO FLANKING BUGS.");
      line(466, "ONLY BEETLES (CLIMB) AND HOPPERS (JUMP)");
      line(492, "CAN CROSS CLOSED GATES.");
      break;
    }

    case 3: {
      // Page 4: All 5 bug movements with real icons.
      heading(4, "THE FIVE BUGS");
      struct BugGuide {
        hive::Bug bug;
        const char* title;
        const char* line1;
        const char* line2;
      };
      const BugGuide guides[5] = {
          {hive::Bug::Queen, "QUEEN BEE (x1)", "SLIDES 1 SPACE ALONG THE HIVE.",
           "MUST BE PLACED BY TURN 4."},
          {hive::Bug::Beetle, "BEETLE (x2)", "MOVES 1 SPACE OR CLIMBS ONTO STACKS.",
           "PINS BUGS BELOW AND SETS STACK COLOR."},
          {hive::Bug::Grasshopper, "GRASSHOPPER (x3)", "JUMPS STRAIGHT OVER 1+ BUGS",
           "TO THE VERY FIRST EMPTY SPACE."},
          {hive::Bug::Spider, "SPIDER (x2)", "SLIDES EXACTLY 3 SPACES ALONG",
           "THE HIVE EDGE. NO BACKTRACKING."},
          {hive::Bug::Ant, "SOLDIER ANT (x3)", "SLIDES ANY DISTANCE AROUND THE",
           "OUTSIDE EDGE OF THE HIVE."},
      };

      int16_t y = static_cast<int16_t>(body.y + 48);
      const int16_t rowH = 88;
      for (int i = 0; i < 5; ++i) {
        const fui::Rect row = fui::makeRect(body.x, y, body.width, static_cast<int16_t>(rowH - 6));
        screen.target().stroke(row, fui::Paint::solid(fui::Color::Black), toybox::kHairline);
        const int16_t hexCx = static_cast<int16_t>(row.x + 36);
        const int16_t hexCy = static_cast<int16_t>(row.y + row.height / 2);
        drawPieceHex(screen, hexCx, hexCy, 14, hexHalfHeight(14), (i % 2 == 0) ? hive::kWhite : hive::kBlack,
                     guides[i].bug, false);

        const int16_t tx = static_cast<int16_t>(row.x + 76);
        const int16_t tw = static_cast<int16_t>(row.width - 84);
        drawTextLine(screen, fui::makeRect(tx, static_cast<int16_t>(row.y + 6), tw, 24), guides[i].title,
                     toybox::kUiFont, toybox::kUiCut, fui::TextAlign::Left);
        drawTextLine(screen, fui::makeRect(tx, static_cast<int16_t>(row.y + 34), tw, 20), guides[i].line1,
                     toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Left);
        drawTextLine(screen, fui::makeRect(tx, static_cast<int16_t>(row.y + 56), tw, 20), guides[i].line2,
                     toybox::kTileFont, toybox::kTileCut, fui::TextAlign::Left);
        y = static_cast<int16_t>(y + rowH);
      }
      break;
    }

    case 4: {
      // Page 5: Stacking, Pass & Touch Controls.
      heading(4, "STACKING & CONTROLS");
      const fui::Rect diag = fui::makeRect(body.x, static_cast<int16_t>(body.y + 48), body.width, 170);
      toybox::bracket(screen, diag, 14, toybox::kRule);

      const int16_t cx = static_cast<int16_t>(diag.x + diag.width / 2);
      const int16_t cy = static_cast<int16_t>(diag.y + diag.height / 2);
      const int16_t a = 18;
      const int16_t h = hexHalfHeight(a);
      drawPieceHex(screen, cx, cy, a, h, hive::kBlack, hive::Bug::Beetle, false);
      drawBadge(screen, static_cast<int16_t>(cx + a - 6), static_cast<int16_t>(cy - h - 2), "x2", false);
      drawBadge(screen, static_cast<int16_t>(cx - a - 14), static_cast<int16_t>(cy + h - 14), "WQ", false);

      line(240, "BEETLE STACKS SHOW x2/x3 AT TOP-RIGHT");
      line(266, "AND WQ/BQ WHEN COVERING A QUEEN.");
      line(292, "TAP A STACK TO INSPECT ITS LAYERS.");
      line(332, "PASS ONLY WHEN ZERO MOVES EXIST.");
      line(358, "3-FOLD REPETITION IS A DRAW.");
      line(398, "CONTROLS: TAP A RESERVE OR BOARD BUG,");
      line(424, "THEN TAP A DASHED HEX TO MOVE.");
      line(450, "WHEN ZOOMED OUT, TAP TWICE TO CONFIRM.");
      line(476, "USE < ^ v > TO PAN AND CTR TO RECENTER.");
      break;
    }
  }

  // Bottom nav bar: PREV | page dots | NEXT / DONE.
  const int16_t btnW = 128;
  fui::ButtonProps prev;
  prev.label = "PREV";
  prev.action = ActionHowToPrev;
  prev.enabled = page > 0;
  prev.borderEdges = fui::EdgesAll;
  prev.styles = prev.enabled ? toybox::rowStyles() : toybox::disabledStepperStyles();
  screen.button(prev, fui::makeRect(content.x, navY, btnW, toybox::kPillHeight));

  fui::ButtonProps next;
  next.label = (page + 1 < kHowToPages) ? "NEXT" : (model.fromGame ? "BACK" : "DONE");
  next.action = ActionHowToNext;
  next.borderEdges = fui::EdgesNone;
  screen.button(next, fui::makeRect(static_cast<int16_t>(content.right() - btnW), navY, btnW, toybox::kPillHeight));

  const int16_t dotsW = static_cast<int16_t>(kHowToPages * 18 - 8);
  int16_t dx = static_cast<int16_t>(content.x + (content.width - dotsW) / 2);
  const int16_t dotY = static_cast<int16_t>(navY + (toybox::kPillHeight - 10) / 2);
  for (int i = 0; i < kHowToPages; ++i) {
    const fui::Rect dot = fui::makeRect(dx, dotY, 10, 10);
    if (i == page) {
      screen.target().fill(dot, fui::Paint::solid(fui::Color::Black));
    } else {
      screen.target().stroke(dot, fui::Paint::solid(fui::Color::Black), toybox::kHairline);
    }
    dx = static_cast<int16_t>(dx + 18);
  }
}

}  // namespace hiveui
