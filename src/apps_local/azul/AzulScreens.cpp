#include "AzulScreens.h"

#include <cstdio>
#include <cstring>

#include "../link/LinkScreens.h"
#include "../ui/ToyboxFormat.h"

namespace azului {

namespace {

using namespace azul;

bool rectContains(const fui::Rect& r, const int x, const int y) {
  return r.width > 0 && r.height > 0 && x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

fui::TextStyle textStyle(const fui::FontId font, const fui::TextAlign align,
                         const fui::Color color = fui::Color::Black) {
  fui::TextStyle s;
  s.font = font;
  s.align = align;
  s.color = color;
  return s;
}

void drawDashedRect(toybox::Screen& screen, const fui::Rect& r, const int16_t thickness = 2) {
  auto& target = screen.target();
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const int16_t right = static_cast<int16_t>(r.x + r.width);
  const int16_t bottom = static_cast<int16_t>(r.y + r.height);
  for (int16_t x = r.x; x < right; x = static_cast<int16_t>(x + 10)) {
    const int16_t seg = static_cast<int16_t>(x + 6 <= right ? 6 : right - x);
    target.fill(fui::makeRect(x, r.y, seg, thickness), ink);
    target.fill(fui::makeRect(x, static_cast<int16_t>(bottom - thickness), seg, thickness), ink);
  }
  for (int16_t y = r.y; y < bottom; y = static_cast<int16_t>(y + 10)) {
    const int16_t seg = static_cast<int16_t>(y + 6 <= bottom ? 6 : bottom - y);
    target.fill(fui::makeRect(r.x, y, thickness, seg), ink);
    target.fill(fui::makeRect(static_cast<int16_t>(right - thickness), y, thickness, seg), ink);
  }
}

void drawHeader(toybox::Screen& screen, const char* title, const char* rightLabel = nullptr,
                const int16_t rightReserve = 0) {
  fui::HeaderProps header;
  header.title = title;
  header.rightLabel = rightLabel;
  header.rightReserve = rightReserve;
  header.subtitleText = textStyle(toybox::kUiFont, fui::TextAlign::Right, fui::Color::White);
  header.borderEdges = fui::EdgesNone;
  toybox::headerBand(screen, header);
  screen.insetContent(fui::Insets{toybox::kGutter, toybox::kMargin, 10, toybox::kMargin});
}

// Draws the First-Player [1] token inside `rect`.
void drawFirstPlayerToken(toybox::Screen& screen, const fui::Rect& rect) {
  auto& target = screen.target();
  target.fill(rect, fui::Paint::solid(fui::Color::Black));
  const fui::Rect inner =
      fui::makeRect(static_cast<int16_t>(rect.x + 3), static_cast<int16_t>(rect.y + 3),
                    static_cast<int16_t>(rect.width - 6), static_cast<int16_t>(rect.height - 6));
  target.fill(inner, fui::Paint::solid(fui::Color::White));
  target.stroke(inner, fui::Paint::solid(fui::Color::Black), 1);
  const fui::FontId font = rect.height >= 34 ? toybox::kUiFont : toybox::kSmallFont;
  const toybox::CutMetrics& cut = rect.height >= 34 ? toybox::kUiCut : toybox::kTileCut;
  target.text(toybox::inkCentred(rect, cut), "1", textStyle(font, fui::TextAlign::Center));
}

// Draws a subtle motif hint inside an empty Wall cell so players can read the
// cyclic layout without cluttering filled tiles.
void drawWallGhost(toybox::Screen& screen, const fui::Rect& rect, const uint8_t motif, const bool targetHint) {
  auto& target = screen.target();
  target.fill(rect, fui::Paint::solid(fui::Color::White));
  target.stroke(rect, fui::Paint::solid(fui::Color::Black), toybox::kHairline);

  const int16_t cx = static_cast<int16_t>(rect.x + rect.width / 2);
  const int16_t cy = static_cast<int16_t>(rect.y + rect.height / 2);
  const int16_t r = static_cast<int16_t>(rect.width / 6);
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const fui::Paint light = fui::Paint::dither(fui::Color::LightGray);

  if (targetHint) {
    target.fill(fui::makeRect(static_cast<int16_t>(rect.x + 2), static_cast<int16_t>(rect.y + 2),
                              static_cast<int16_t>(rect.width - 4), static_cast<int16_t>(rect.height - 4)),
                light);
    toybox::bracket(screen, rect, 8, 3);
  }

  switch (motif) {
    case 0: {
      // Mini star hint: 4-point small plus + center dot.
      target.fill(fui::makeRect(static_cast<int16_t>(cx - 1), static_cast<int16_t>(cy - r), 2,
                                static_cast<int16_t>(r * 2 + 1)),
                  ink);
      target.fill(fui::makeRect(static_cast<int16_t>(cx - r), static_cast<int16_t>(cy - 1),
                                static_cast<int16_t>(r * 2 + 1), 2),
                  ink);
      target.fill(fui::makeRect(static_cast<int16_t>(cx - 2), static_cast<int16_t>(cy - 2), 5, 5), ink);
      break;
    }
    case 1: {
      // Mini hollow diamond hint.
      const fui::Point top{cx, static_cast<int16_t>(cy - r)};
      const fui::Point right{static_cast<int16_t>(cx + r), cy};
      const fui::Point bottom{cx, static_cast<int16_t>(cy + r)};
      const fui::Point left{static_cast<int16_t>(cx - r), cy};
      target.line(top, right, 1, ink);
      target.line(right, bottom, 1, ink);
      target.line(bottom, left, 1, ink);
      target.line(left, top, 1, ink);
      break;
    }
    case 2: {
      // Mini diagonal stripes hint (2 parallel diagonals).
      target.line(fui::Point{static_cast<int16_t>(cx - r), static_cast<int16_t>(cy + r - 3)},
                  fui::Point{static_cast<int16_t>(cx + r - 3), static_cast<int16_t>(cy - r)}, 1, ink);
      target.line(fui::Point{static_cast<int16_t>(cx - r + 3), static_cast<int16_t>(cy + r)},
                  fui::Point{static_cast<int16_t>(cx + r), static_cast<int16_t>(cy - r + 3)}, 1, ink);
      break;
    }
    case 3: {
      // Mini thin cross hint.
      target.line(fui::Point{cx, static_cast<int16_t>(cy - r)}, fui::Point{cx, static_cast<int16_t>(cy + r)}, 2, ink);
      target.line(fui::Point{static_cast<int16_t>(cx - r), cy}, fui::Point{static_cast<int16_t>(cx + r), cy}, 2, ink);
      break;
    }
    case 4: {
      // Mini 2x2 checker hint.
      const int16_t s = static_cast<int16_t>(r > 3 ? r - 1 : 3);
      target.fill(fui::makeRect(static_cast<int16_t>(cx - s), static_cast<int16_t>(cy - s), s, s), ink);
      target.fill(fui::makeRect(cx, cy, s, s), ink);
      target.stroke(fui::makeRect(static_cast<int16_t>(cx - s), static_cast<int16_t>(cy - s),
                                  static_cast<int16_t>(s * 2), static_cast<int16_t>(s * 2)),
                    ink, 1);
      break;
    }
  }
}

void describeLastMove(const Game& game, const int seat, const char* oppName, char* out, const size_t cap) {
  if (!game.hasLastMove) {
    out[0] = '\0';
    return;
  }
  const char* who = game.lastMover == static_cast<uint8_t>(seat) ? "YOU" : (oppName && oppName[0] ? oppName : "AI");
  const char* motif = motifName(game.lastMotif);
  if (game.lastDest == kDestFloor) {
    std::snprintf(out, cap, "%s: %u %s -> FLOOR", who, static_cast<unsigned>(game.lastCount), motif);
  } else {
    std::snprintf(out, cap, "%s: %u %s -> ROW %u", who, static_cast<unsigned>(game.lastCount), motif,
                  static_cast<unsigned>(game.lastDest + 1));
  }
}

}  // namespace

void drawMotifTile(toybox::Screen& screen, const fui::Rect& rect, const uint8_t motif, const bool selected) {
  auto& target = screen.target();
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);
  const fui::Paint white = fui::Paint::solid(fui::Color::White);

  // Knock out ground first so nothing underneath bleeds through.
  target.fill(rect, white);
  target.stroke(rect, black, 2);

  const int16_t ix = static_cast<int16_t>(rect.x + 2);
  const int16_t iy = static_cast<int16_t>(rect.y + 2);
  const int16_t iw = static_cast<int16_t>(rect.width - 4);
  const int16_t ih = static_cast<int16_t>(rect.height - 4);
  const int16_t cx = static_cast<int16_t>(rect.x + rect.width / 2);
  const int16_t cy = static_cast<int16_t>(rect.y + rect.height / 2);

  if (iw >= 6 && ih >= 6) {
    switch (motif) {
      case 0: {
        // STAR: Solid black Azulejo tile with crisp white 4-point compass star.
        target.fill(fui::makeRect(ix, iy, iw, ih), black);
        const int16_t arm = static_cast<int16_t>((iw < ih ? iw : ih) / 2 - 2);
        const int16_t waist = static_cast<int16_t>(arm / 3 > 2 ? arm / 3 : 2);
        // Vertical diamond spike.
        target.triangle(fui::Point{cx, static_cast<int16_t>(cy - arm)},
                        fui::Point{static_cast<int16_t>(cx + waist), cy},
                        fui::Point{static_cast<int16_t>(cx - waist), cy}, white);
        target.triangle(fui::Point{cx, static_cast<int16_t>(cy + arm)},
                        fui::Point{static_cast<int16_t>(cx + waist), cy},
                        fui::Point{static_cast<int16_t>(cx - waist), cy}, white);
        // Horizontal diamond spike.
        target.triangle(fui::Point{static_cast<int16_t>(cx - arm), cy},
                        fui::Point{cx, static_cast<int16_t>(cy - waist)},
                        fui::Point{cx, static_cast<int16_t>(cy + waist)}, white);
        target.triangle(fui::Point{static_cast<int16_t>(cx + arm), cy},
                        fui::Point{cx, static_cast<int16_t>(cy - waist)},
                        fui::Point{cx, static_cast<int16_t>(cy + waist)}, white);
        // Crisp tiny black eye in the star center.
        if (arm >= 10) {
          target.fill(fui::makeRect(static_cast<int16_t>(cx - 2), static_cast<int16_t>(cy - 2), 4, 4), black);
        }
        break;
      }
      case 1: {
        // DIAMOND: White tile with bold filled black diamond and white center pip.
        const int16_t r = static_cast<int16_t>((iw < ih ? iw : ih) / 2 - 3);
        target.triangle(fui::Point{cx, static_cast<int16_t>(cy - r)}, fui::Point{static_cast<int16_t>(cx + r), cy},
                        fui::Point{static_cast<int16_t>(cx - r), cy}, black);
        target.triangle(fui::Point{cx, static_cast<int16_t>(cy + r)}, fui::Point{static_cast<int16_t>(cx + r), cy},
                        fui::Point{static_cast<int16_t>(cx - r), cy}, black);
        if (r >= 8) {
          const int16_t ir = static_cast<int16_t>(r / 3);
          target.triangle(fui::Point{cx, static_cast<int16_t>(cy - ir)}, fui::Point{static_cast<int16_t>(cx + ir), cy},
                          fui::Point{static_cast<int16_t>(cx - ir), cy}, white);
          target.triangle(fui::Point{cx, static_cast<int16_t>(cy + ir)}, fui::Point{static_cast<int16_t>(cx + ir), cy},
                          fui::Point{static_cast<int16_t>(cx - ir), cy}, white);
        }
        break;
      }
      case 2: {
        // STRIPE: Bold 45-degree diagonal Azulejo bands.
        const int16_t step = iw >= 28 ? 9 : 6;
        const uint8_t thick = iw >= 28 ? 3 : 2;
        for (int16_t d = static_cast<int16_t>(-ih); d < iw + ih; d = static_cast<int16_t>(d + step)) {
          // Diagonal segment y - iy = -(x - ix) + d clipped to [0, iw-1] x [0, ih-1].
          int16_t x0 = d < ih ? 0 : static_cast<int16_t>(d - (ih - 1));
          int16_t y0 = static_cast<int16_t>(d - x0);
          int16_t x1 = d < iw ? d : static_cast<int16_t>(iw - 1);
          int16_t y1 = static_cast<int16_t>(d - x1);
          if (x0 <= x1 && y0 >= 0 && y0 < ih && y1 >= 0 && y1 < ih) {
            target.line(fui::Point{static_cast<int16_t>(ix + x0), static_cast<int16_t>(iy + y0)},
                        fui::Point{static_cast<int16_t>(ix + x1), static_cast<int16_t>(iy + y1)}, thick, black);
          }
        }
        // Re-stroke border cleanly over stripe ends.
        target.stroke(rect, black, 2);
        break;
      }
      case 3: {
        // CROSS: Bold Greek cross with 4 corner mosaic dots.
        const int16_t pad = iw >= 28 ? 5 : 3;
        const int16_t bar = static_cast<int16_t>(iw / 3 > 4 ? iw / 3 : 4);
        target.fill(fui::makeRect(static_cast<int16_t>(cx - bar / 2), static_cast<int16_t>(iy + pad), bar,
                                  static_cast<int16_t>(ih - pad * 2)),
                    black);
        target.fill(fui::makeRect(static_cast<int16_t>(ix + pad), static_cast<int16_t>(cy - bar / 2),
                                  static_cast<int16_t>(iw - pad * 2), bar),
                    black);
        if (iw >= 28) {
          const int16_t dot = 3;
          target.fill(fui::makeRect(static_cast<int16_t>(ix + 3), static_cast<int16_t>(iy + 3), dot, dot), black);
          target.fill(fui::makeRect(static_cast<int16_t>(ix + iw - 3 - dot), static_cast<int16_t>(iy + 3), dot, dot),
                      black);
          target.fill(fui::makeRect(static_cast<int16_t>(ix + 3), static_cast<int16_t>(iy + ih - 3 - dot), dot, dot),
                      black);
          target.fill(fui::makeRect(static_cast<int16_t>(ix + iw - 3 - dot), static_cast<int16_t>(iy + ih - 3 - dot),
                                    dot, dot),
                      black);
        }
        break;
      }
      case 4: {
        // CHECKER: Crisp 3x3 quincunx Azulejo mosaic (5 black squares on white).
        const int16_t cellW = static_cast<int16_t>(iw / 3);
        const int16_t cellH = static_cast<int16_t>(ih / 3);
        const int16_t offX = static_cast<int16_t>(ix + (iw - cellW * 3) / 2);
        const int16_t offY = static_cast<int16_t>(iy + (ih - cellH * 3) / 2);
        for (int r = 0; r < 3; ++r) {
          for (int c = 0; c < 3; ++c) {
            if (((r + c) & 1) == 0) {
              target.fill(fui::makeRect(static_cast<int16_t>(offX + c * cellW), static_cast<int16_t>(offY + r * cellH),
                                        cellW, cellH),
                          black);
            }
          }
        }
        break;
      }
      default:
        break;
    }
  }

  if (selected) {
    // Bold outer selection halo in the gap around the tile.
    const fui::Rect halo =
        fui::makeRect(static_cast<int16_t>(rect.x - 3), static_cast<int16_t>(rect.y - 3),
                      static_cast<int16_t>(rect.width + 6), static_cast<int16_t>(rect.height + 6));
    target.stroke(halo, black, 2);
  }
}

void drawMiniWall(toybox::Screen& screen, const fui::Rect& bounds, const uint8_t wallMask[kWallSize],
                  const uint8_t highlightRowMask) {
  const int16_t gap = 3;
  const int16_t avail = bounds.width < bounds.height ? bounds.width : bounds.height;
  const int16_t cell = static_cast<int16_t>((avail - gap * (kWallSize - 1)) / kWallSize);
  if (cell < 8) return;

  const int16_t total = static_cast<int16_t>(cell * kWallSize + gap * (kWallSize - 1));
  const int16_t startX = static_cast<int16_t>(bounds.x + (bounds.width - total) / 2);
  const int16_t startY = static_cast<int16_t>(bounds.y + (bounds.height - total) / 2);

  for (int r = 0; r < kWallSize; ++r) {
    for (int c = 0; c < kWallSize; ++c) {
      const fui::Rect tile = fui::makeRect(static_cast<int16_t>(startX + c * (cell + gap)),
                                           static_cast<int16_t>(startY + r * (cell + gap)), cell, cell);
      const uint8_t motif = wallMotif(r, c);
      if ((wallMask[r] & static_cast<uint8_t>(1u << c)) != 0) {
        drawMotifTile(screen, tile, motif, false);
        if ((highlightRowMask & static_cast<uint8_t>(1u << r)) != 0) {
          toybox::bracket(screen,
                          fui::makeRect(static_cast<int16_t>(tile.x - 2), static_cast<int16_t>(tile.y - 2),
                                        static_cast<int16_t>(tile.width + 4), static_cast<int16_t>(tile.height + 4)),
                          6, 2);
        }
      } else {
        drawWallGhost(screen, tile, motif, false);
      }
    }
  }
}

// --- Front-Door Menu --------------------------------------------------------

int menuRowCount(const MenuModel& model) { return model.inProgress ? 5 : 4; }

MenuRow menuRowAt(const MenuModel& model, const int visibleIndex) {
  if (model.inProgress) {
    if (visibleIndex < 0 || visibleIndex >= static_cast<int>(MenuRow::Count)) return MenuRow::Count;
    return static_cast<MenuRow>(visibleIndex);
  }
  if (visibleIndex < 0 || visibleIndex >= 4) return MenuRow::Count;
  return static_cast<MenuRow>(visibleIndex + 1);
}

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  drawHeader(screen, "AZUL", "TILE DRAFTING");

  const fui::Rect body = screen.body();
  auto& target = screen.target();

  // Landscape split: Left column = record + action doors, Right column = data ornament.
  const int16_t gutter = 24;
  const int16_t rightW = 304;
  const int16_t leftW = static_cast<int16_t>(body.width - rightW - gutter);
  const fui::Rect leftCol = fui::makeRect(body.x, body.y, leftW, body.height);
  const fui::Rect rightCol = fui::makeRect(static_cast<int16_t>(body.x + leftW + gutter), body.y, rightW, body.height);

  // Record strip on left top.
  constexpr int kRecordChars = 4 * toybox::kIntChars + toybox::literalChars("W   L   D   BEST ") + 16;
  char recordBuf[kRecordChars];
  if (model.wins + model.losses + model.draws > 0) {
    if (model.draws > 0) {
      std::snprintf(recordBuf, sizeof(recordBuf), "%dW  %dL  %dD   BEST %d", model.wins, model.losses, model.draws,
                    model.highScore);
    } else {
      std::snprintf(recordBuf, sizeof(recordBuf), "%dW  %dL   BEST %d", model.wins, model.losses, model.highScore);
    }
  } else {
    std::snprintf(recordBuf, sizeof(recordBuf), "SOLO VS AI  OR  2P NEARBY");
  }
  target.text(toybox::inkCentred(fui::makeRect(leftCol.x, leftCol.y, leftCol.width, 28), toybox::kUiCut), recordBuf,
              textStyle(toybox::kUiFont, fui::TextAlign::Left));
  target.fill(fui::makeRect(leftCol.x, static_cast<int16_t>(leftCol.y + 34), leftCol.width, toybox::kRule),
              fui::Paint::solid(fui::Color::Black));

  // Action rows below the rule.
  const int count = menuRowCount(model);
  fui::ListItem items[5];
  constexpr int kResumeChars = 3 * toybox::kIntChars + toybox::literalChars("R   -") + 8;
  char resumeVal[kResumeChars];
  std::snprintf(resumeVal, sizeof(resumeVal), "R%d  %d-%d", model.resumeRound, model.resumeMyScore,
                model.resumeOppScore);

  int nearbyVisibleIdx = -1;
  for (int i = 0; i < count; ++i) {
    const MenuRow row = menuRowAt(model, i);
    items[i].actionValue = static_cast<int>(row);
    switch (row) {
      case MenuRow::Resume:
        items[i].label = "RESUME";
        items[i].value = resumeVal;
        break;
      case MenuRow::NewGame:
        items[i].label = "NEW GAME";
        break;
      case MenuRow::Difficulty:
        items[i].label = "AI LEVEL";
        items[i].value = difficultyLabel(model.difficulty);
        break;
      case MenuRow::PlayNearby:
        items[i].label = "PLAY NEARBY";
        nearbyVisibleIdx = i;
        break;
      case MenuRow::HowToPlay:
        items[i].label = "HOW TO PLAY";
        break;
      case MenuRow::Count:
        break;
    }
  }

  const int16_t listTop = static_cast<int16_t>(leftCol.y + 48);
  const fui::Rect listBand =
      fui::makeRect(leftCol.x, listTop, leftCol.width, static_cast<int16_t>(leftCol.bottom() - listTop));
  fui::ListProps list;
  list.items = items;
  list.count = static_cast<uint16_t>(count);
  list.selectedIndex = static_cast<int16_t>(model.selected);
  list.action = ActionMenuRow;
  fui::list(screen.frame(), listBand, screen.resolveListProps(list));

  if (nearbyVisibleIdx >= 0) {
    toybox::iconAtRowRight(screen, listBand, nearbyVisibleIdx, 0, linkui::nearbyMark(),
                           model.selected == nearbyVisibleIdx);
  }

  // Right column: Corner-bracketed Azulejo Wall ornament carrying real game data.
  const fui::Rect ornamentBox = fui::makeRect(rightCol.x, rightCol.y, rightCol.width, rightCol.height);
  toybox::bracket(screen, ornamentBox, 18, toybox::kFrame);

  const char* captionTop = "AZULEJO WALL";
  constexpr int kCapChars = 3 * toybox::kIntChars + toybox::literalChars("LAST WON  -  ROUND ") + 16;
  char captionBottom[kCapChars];

  uint8_t displayWall[kWallSize] = {};
  if (model.ornamentLive) {
    captionTop = "GAME IN PROGRESS";
    std::snprintf(captionBottom, sizeof(captionBottom), "ROUND %d   %d - %d", model.resumeRound, model.resumeMyScore,
                  model.resumeOppScore);
    for (int r = 0; r < kWallSize; ++r) displayWall[r] = model.ornamentWall[r];
  } else if (model.hasHistory) {
    captionTop = "LAST WALL";
    const char* verdict = model.lastScore == model.lastOppScore ? "DRAW" : (model.lastWon ? "WON" : "LOST");
    std::snprintf(captionBottom, sizeof(captionBottom), "%s  %d - %d", verdict, model.lastScore, model.lastOppScore);
    for (int r = 0; r < kWallSize; ++r) displayWall[r] = model.ornamentWall[r];
  } else {
    captionTop = "FIVE MOTIFS";
    std::snprintf(captionBottom, sizeof(captionBottom), "FILL A ROW TO END");
    // Showcase the 5 motifs along the main diagonal on a brand-new card.
    for (int r = 0; r < kWallSize; ++r) displayWall[r] = static_cast<uint8_t>(1u << r);
  }

  target.text(
      toybox::inkCentred(fui::makeRect(ornamentBox.x + 12, static_cast<int16_t>(ornamentBox.y + 14),
                                       static_cast<int16_t>(ornamentBox.width - 24), 24),
                         toybox::kUiCut),
      captionTop, textStyle(toybox::kUiFont, fui::TextAlign::Center));

  const fui::Rect wallArea =
      fui::makeRect(static_cast<int16_t>(ornamentBox.x + 24), static_cast<int16_t>(ornamentBox.y + 52),
                    static_cast<int16_t>(ornamentBox.width - 48), static_cast<int16_t>(ornamentBox.height - 104));
  drawMiniWall(screen, wallArea, displayWall);

  target.text(
      toybox::inkCentred(fui::makeRect(ornamentBox.x + 12, static_cast<int16_t>(ornamentBox.bottom() - 36),
                                       static_cast<int16_t>(ornamentBox.width - 24), 24),
                         toybox::kTileCut),
      captionBottom, textStyle(toybox::kSmallFont, fui::TextAlign::Center));
}

// --- Active Play Board ------------------------------------------------------

BoardHit BoardLayout::hitTest(const int x, const int y) const {
  BoardHit none;
  for (int f = 0; f < kFactoryCount; ++f) {
    if (!rectContains(factoryDish[f], x, y)) continue;
    for (int s = 0; s < kFactorySize; ++s) {
      if (factorySlotMotif[f][s] < kMotifCount && rectContains(factorySlot[f][s], x, y)) {
        return BoardHit{BoardHit::Kind::FactoryTile, static_cast<uint8_t>(f), factorySlotMotif[f][s], 0};
      }
    }
    // Nearest occupied tile inside the same dish if tap landed in the 4px seam.
    int bestDist = 1000000;
    uint8_t bestMotif = kNoMotif;
    for (int s = 0; s < kFactorySize; ++s) {
      if (factorySlotMotif[f][s] >= kMotifCount) continue;
      const int cx = factorySlot[f][s].x + factorySlot[f][s].width / 2;
      const int cy = factorySlot[f][s].y + factorySlot[f][s].height / 2;
      const int d = (x - cx) * (x - cx) + (y - cy) * (y - cy);
      if (d < bestDist) {
        bestDist = d;
        bestMotif = factorySlotMotif[f][s];
      }
    }
    if (bestMotif < kMotifCount) {
      return BoardHit{BoardHit::Kind::FactoryTile, static_cast<uint8_t>(f), bestMotif, 0};
    }
  }

  if (rectContains(centerBox, x, y)) {
    for (int m = 0; m < kMotifCount; ++m) {
      if (centerPilePresent[m] && rectContains(centerPile[m], x, y)) {
        return BoardHit{BoardHit::Kind::CenterMotif, kSourceCenter, static_cast<uint8_t>(m), 0};
      }
    }
  }

  for (int r = 0; r < kPatternLines; ++r) {
    if (rectContains(patternLine[r], x, y)) {
      return BoardHit{BoardHit::Kind::PatternLine, 0, 0, static_cast<uint8_t>(r)};
    }
  }

  if (rectContains(floorBox, x, y)) {
    return BoardHit{BoardHit::Kind::FloorLine, 0, 0, kDestFloor};
  }

  return none;
}

void buildBoard(toybox::Screen& screen, const BoardModel& model, BoardLayout& layout) {
  layout = BoardLayout{};
  if (model.game == nullptr) return;
  const Game& game = *model.game;

  const int mySeat = model.seat & 1;
  const int oppSeat = mySeat ^ 1;
  const int shownSeat = model.viewingOpponent ? oppSeat : mySeat;
  const PlayerBoard& shownBoard = game.players[shownSeat];
  const char* oppLabel = (model.opponentShortName && model.opponentShortName[0]) ? model.opponentShortName : "AI";

  // Header band: Title on left, live score & round right of center, plus
  // compact [OPP]/[YOU] and [?] chips on the far right of the black band.
  constexpr int kTitleChars = toybox::kIntChars + toybox::literalChars("AZUL  R") + 4;
  char titleBuf[kTitleChars];
  std::snprintf(titleBuf, sizeof(titleBuf), "AZUL  R%u", static_cast<unsigned>(game.round));

  constexpr int kScoreChars = 2 * toybox::kIntChars + 32;
  char scoreBuf[kScoreChars];
  std::snprintf(scoreBuf, sizeof(scoreBuf), "YOU %u  -  %s %u", static_cast<unsigned>(game.players[mySeat].score),
                oppLabel, static_cast<unsigned>(game.players[oppSeat].score));

  const int16_t helpW = 46;
  const int16_t viewW = 114;
  const int16_t chipGap = 8;
  const int16_t chipH = 36;
  const int16_t reserveRight = static_cast<int16_t>(helpW + viewW + chipGap * 2 + toybox::kMargin);

  drawHeader(screen, titleBuf, scoreBuf, reserveRight);

  // Place the two header chips inside the visible band area.
  const fui::Rect band = toybox::headerBandRect(screen);
  const int16_t chipY = toybox::bandCenterY(screen, chipH);
  const fui::Rect helpRect =
      fui::makeRect(static_cast<int16_t>(band.right() - toybox::kMargin - helpW), chipY, helpW, chipH);
  const fui::Rect viewRect =
      fui::makeRect(static_cast<int16_t>(helpRect.x - chipGap - viewW), chipY, viewW, chipH);

  fui::ButtonProps viewBtn;
  viewBtn.label = model.viewingOpponent ? "YOURS" : "OPPONENT";
  viewBtn.action = ActionToggleView;
  viewBtn.styles = model.viewingOpponent ? toybox::bandFilledStyles() : toybox::bandOutlineStyles();
  viewBtn.text = textStyle(toybox::kSmallFont, fui::TextAlign::Center,
                           model.viewingOpponent ? fui::Color::Black : fui::Color::White);
  screen.button(viewBtn, viewRect);

  fui::ButtonProps helpBtn;
  helpBtn.label = "?";
  helpBtn.action = ActionOpenHowTo;
  helpBtn.styles = toybox::bandOutlineStyles();
  helpBtn.text = textStyle(toybox::kUiFont, fui::TextAlign::Center, fui::Color::White);
  screen.button(helpBtn, helpRect);

  const fui::Rect body = screen.body();
  auto& target = screen.target();
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);
  const fui::Paint white = fui::Paint::solid(fui::Color::White);

  // Horizontal split: Left = Factories + Center + Status (~306px), Right = Board (~450px).
  const int16_t splitGap = 12;
  const int16_t rightW = 450;
  const int16_t leftW = static_cast<int16_t>(body.width - rightW - splitGap);
  const fui::Rect leftPane = fui::makeRect(body.x, body.y, leftW, body.height);
  const fui::Rect rightPane =
      fui::makeRect(static_cast<int16_t>(body.x + leftW + splitGap), body.y, rightW, body.height);

  // Subtle vertical divider between drafting table and player board.
  target.fill(fui::makeRect(static_cast<int16_t>(leftPane.right() + splitGap / 2 - 1), body.y, 2, body.height), black);

  // --- LEFT PANE: 5 Factory Displays (3 top, 2 staggered bottom) ------------
  const int16_t dishGap = 12;
  const int16_t dishSize = static_cast<int16_t>((leftPane.width - dishGap * 2) / 3);  // 94px on 800x480
  const int16_t rowGap = 10;
  const int16_t tileGap = 4;
  const int16_t dishPad = 7;
  const int16_t fTileSize = static_cast<int16_t>((dishSize - dishPad * 2 - tileGap) / 2);

  for (int f = 0; f < kFactoryCount; ++f) {
    int16_t dx = 0;
    int16_t dy = 0;
    if (f < 3) {
      dx = static_cast<int16_t>(leftPane.x + f * (dishSize + dishGap));
      dy = leftPane.y;
    } else {
      const int16_t row2W = static_cast<int16_t>(dishSize * 2 + dishGap);
      const int16_t startX = static_cast<int16_t>(leftPane.x + (leftPane.width - row2W) / 2);
      dx = static_cast<int16_t>(startX + (f - 3) * (dishSize + dishGap));
      dy = static_cast<int16_t>(leftPane.y + dishSize + rowGap);
    }
    const fui::Rect dish = fui::makeRect(dx, dy, dishSize, dishSize);
    layout.factoryDish[f] = dish;

    const bool hasTiles = factoryTileCount(game, f) > 0;
    target.fill(dish, white);
    if (hasTiles) {
      target.stroke(dish, black, 2);
    } else {
      drawDashedRect(screen, dish, 1);
    }

    for (int s = 0; s < kFactorySize; ++s) {
      const uint8_t motif = game.factories[f][s];
      layout.factorySlotMotif[f][s] = motif;
      const int col = s & 1;
      const int row = s >> 1;
      const fui::Rect tRect =
          fui::makeRect(static_cast<int16_t>(dish.x + dishPad + col * (fTileSize + tileGap)),
                        static_cast<int16_t>(dish.y + dishPad + row * (fTileSize + tileGap)), fTileSize, fTileSize);
      layout.factorySlot[f][s] = tRect;
      if (motif < kMotifCount) {
        const bool sel =
            model.hasSelection && model.selectedSrc == static_cast<uint8_t>(f) && model.selectedMotif == motif;
        drawMotifTile(screen, tRect, motif, sel);
      }
    }
  }

  // --- LEFT PANE: Center Pool -----------------------------------------------
  const int16_t centerTop = static_cast<int16_t>(leftPane.y + dishSize * 2 + rowGap + 12);
  const int16_t statusH = 48;
  const int16_t statusTop = static_cast<int16_t>(leftPane.bottom() - statusH);
  const int16_t centerH = static_cast<int16_t>(statusTop - centerTop - 10);
  const fui::Rect centerBox = fui::makeRect(leftPane.x, centerTop, leftPane.width, centerH);
  layout.centerBox = centerBox;

  const int totalCenter = centerTileCount(game);
  target.fill(centerBox, white);
  if (totalCenter > 0 || game.centerHasFirstPlayer != 0) {
    target.stroke(centerBox, black, 2);
  } else {
    drawDashedRect(screen, centerBox, 1);
  }

  target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(centerBox.x + 8),
                                               static_cast<int16_t>(centerBox.y + 4),
                                               static_cast<int16_t>(centerBox.width - 16), 18),
                                 toybox::kTileCut),
              "CENTER POOL", textStyle(toybox::kSmallFont, fui::TextAlign::Left));

  // Count active entries inside center ([1] token + up to 5 motif groups).
  int pileEntries = (game.centerHasFirstPlayer != 0 ? 1 : 0);
  for (int m = 0; m < kMotifCount; ++m) {
    if (game.center[m] > 0) pileEntries++;
  }

  if (pileEntries == 0) {
    target.text(toybox::inkCentred(fui::makeRect(centerBox.x, static_cast<int16_t>(centerBox.y + 26), centerBox.width,
                                                 static_cast<int16_t>(centerBox.height - 30)),
                                   toybox::kTileCut),
                "EMPTY", textStyle(toybox::kSmallFont, fui::TextAlign::Center));
  } else {
    const int16_t slotW = static_cast<int16_t>((centerBox.width - 16) / (pileEntries > 6 ? 6 : pileEntries));
    const int16_t clampedSlotW = slotW > 50 ? 50 : slotW;
    const int16_t tileSize = static_cast<int16_t>(clampedSlotW - 8 > 38 ? 38 : clampedSlotW - 8);
    const int16_t rowW = static_cast<int16_t>(pileEntries * clampedSlotW);
    int16_t curX = static_cast<int16_t>(centerBox.x + (centerBox.width - rowW) / 2);
    const int16_t tileY = static_cast<int16_t>(centerBox.y + 28);

    if (game.centerHasFirstPlayer != 0) {
      const fui::Rect tokRect =
          fui::makeRect(static_cast<int16_t>(curX + (clampedSlotW - tileSize) / 2), tileY, tileSize, tileSize);
      drawFirstPlayerToken(screen, tokRect);
      target.text(toybox::inkCentred(fui::makeRect(curX, static_cast<int16_t>(tileY + tileSize + 4), clampedSlotW, 18),
                                     toybox::kTileCut),
                  "-1", textStyle(toybox::kSmallFont, fui::TextAlign::Center));
      curX = static_cast<int16_t>(curX + clampedSlotW);
    }

    for (int m = 0; m < kMotifCount; ++m) {
      if (game.center[m] == 0) continue;
      layout.centerPilePresent[m] = true;
      layout.centerPile[m] = fui::makeRect(curX, static_cast<int16_t>(centerBox.y + 22), clampedSlotW,
                                           static_cast<int16_t>(centerBox.height - 26));
      const fui::Rect tRect =
          fui::makeRect(static_cast<int16_t>(curX + (clampedSlotW - tileSize) / 2), tileY, tileSize, tileSize);
      const bool sel =
          model.hasSelection && model.selectedSrc == kSourceCenter && model.selectedMotif == static_cast<uint8_t>(m);
      drawMotifTile(screen, tRect, static_cast<uint8_t>(m), sel);

      constexpr int kCntChars = toybox::kIntChars + toybox::literalChars("X") + 1;
      char cntBuf[kCntChars];
      std::snprintf(cntBuf, sizeof(cntBuf), "X%u", static_cast<unsigned>(game.center[m]));
      target.text(toybox::inkCentred(fui::makeRect(curX, static_cast<int16_t>(tileY + tileSize + 4), clampedSlotW, 18),
                                     toybox::kTileCut),
                  cntBuf, textStyle(toybox::kSmallFont, fui::TextAlign::Center));
      curX = static_cast<int16_t>(curX + clampedSlotW);
    }
  }

  // --- LEFT PANE: Bottom Status Capsule -------------------------------------
  fui::Rect statusBand = fui::makeRect(leftPane.x, statusTop, leftPane.width, statusH);
  if (model.inLink && model.opponentFaceName && model.opponentFaceName[0]) {
    statusBand = linkui::withOpponentFace(screen, statusBand, model.opponentFaceName);
  }
  target.fill(statusBand, white);
  target.stroke(statusBand, black, 2);

  char statusLine1[48] = {};
  char statusLine2[48] = {};
  if (model.viewingOpponent) {
    std::snprintf(statusLine1, sizeof(statusLine1), "VIEWING %s'S BOARD", oppLabel);
    std::snprintf(statusLine2, sizeof(statusLine2), "TAP YOURS TO PLAY");
  } else if (model.aiThinking) {
    std::snprintf(statusLine1, sizeof(statusLine1), "AI THINKING...");
    describeLastMove(game, mySeat, oppLabel, statusLine2, sizeof(statusLine2));
  } else if (!model.canAct) {
    std::snprintf(statusLine1, sizeof(statusLine1), "%s'S TURN", oppLabel);
    describeLastMove(game, mySeat, oppLabel, statusLine2, sizeof(statusLine2));
  } else if (model.hasSelection) {
    const int n = sourceCount(game, model.selectedSrc, model.selectedMotif);
    std::snprintf(statusLine1, sizeof(statusLine1), "PLACING %d %s", n, motifName(model.selectedMotif));
    std::snprintf(statusLine2, sizeof(statusLine2), "TAP A DASHED ROW OR FLOOR");
  } else {
    std::snprintf(statusLine1, sizeof(statusLine1), "YOUR TURN");
    if (game.hasLastMove) {
      describeLastMove(game, mySeat, oppLabel, statusLine2, sizeof(statusLine2));
    } else {
      std::snprintf(statusLine2, sizeof(statusLine2), "TAP A TILE TO DRAFT");
    }
  }

  target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(statusBand.x + 6),
                                               static_cast<int16_t>(statusBand.y + 4),
                                               static_cast<int16_t>(statusBand.width - 12), 20),
                                 toybox::kTileCut),
              statusLine1, textStyle(toybox::kSmallFont, fui::TextAlign::Center));
  if (statusLine2[0] != '\0') {
    target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(statusBand.x + 6),
                                                 static_cast<int16_t>(statusBand.y + 24),
                                                 static_cast<int16_t>(statusBand.width - 12), 18),
                                   toybox::kTileCut),
                statusLine2, textStyle(toybox::kSmallFont, fui::TextAlign::Center));
  }

  // --- RIGHT PANE: Pattern Lines + 5x5 Wall + Floor Line --------------------
  char boardHeader[48];
  if (model.viewingOpponent) {
    std::snprintf(boardHeader, sizeof(boardHeader), "%s'S BOARD", oppLabel);
  } else {
    std::snprintf(boardHeader, sizeof(boardHeader), "YOUR PATTERN LINES & WALL");
  }
  target.text(toybox::inkCentred(fui::makeRect(rightPane.x, rightPane.y, static_cast<int16_t>(rightPane.width - 110), 22),
                                 toybox::kTileCut),
              boardHeader, textStyle(toybox::kSmallFont, fui::TextAlign::Left));

  constexpr int kBagChars = 2 * toybox::kIntChars + toybox::literalChars("BAG  LID ") + 4;
  char bagBuf[kBagChars];
  std::snprintf(bagBuf, sizeof(bagBuf), "BAG %d  LID %d", bagTileCount(game), lidTileCount(game));
  target.text(toybox::inkCentred(fui::makeRect(rightPane.x, rightPane.y, rightPane.width, 22), toybox::kTileCut), bagBuf,
              textStyle(toybox::kSmallFont, fui::TextAlign::Right));

  // Pattern lines (5 cols) + arrow column + Wall (5 cols) = 450px total.
  const int16_t tileSize = 42;
  const int16_t colGap = 2;
  const int16_t rowStep = 50;
  const int16_t blockW = static_cast<int16_t>(tileSize * 5 + colGap * 4);  // 218px
  const int16_t arrowW = static_cast<int16_t>(rightPane.width - blockW * 2);  // 14px
  const int16_t gridTop = static_cast<int16_t>(rightPane.y + 28);
  const int16_t wallLeft = static_cast<int16_t>(rightPane.x + blockW + arrowW);

  layout.wallGrid = fui::makeRect(wallLeft, gridTop, blockW, static_cast<int16_t>(rowStep * 4 + tileSize));

  for (int r = 0; r < kPatternLines; ++r) {
    const int16_t ry = static_cast<int16_t>(gridTop + r * rowStep);
    const int cap = r + 1;
    const bool legalTarget =
        model.hasSelection && model.canAct && !model.viewingOpponent && canPlaceOnLine(shownBoard, model.selectedMotif, r);

    // Hit rect covers the whole row of pattern lines so row 0 is effortless to tap.
    layout.patternLine[r] = fui::makeRect(rightPane.x, static_cast<int16_t>(ry - 3), blockW,
                                          static_cast<int16_t>(tileSize + 6));

    if (legalTarget) {
      drawDashedRect(screen, layout.patternLine[r], 2);
    }

    // Draw pattern line slots right-aligned toward the Wall.
    const int firstCol = 5 - cap;
    for (int s = 0; s < cap; ++s) {
      // Fill from right to left (official Azul pattern line fill order).
      const int visualCol = 4 - s;
      const fui::Rect slotRect =
          fui::makeRect(static_cast<int16_t>(rightPane.x + visualCol * (tileSize + colGap)), ry, tileSize, tileSize);
      if (s < shownBoard.lineCount[r] && shownBoard.lineMotif[r] < kMotifCount) {
        drawMotifTile(screen, slotRect, shownBoard.lineMotif[r], false);
      } else {
        target.fill(slotRect, white);
        target.stroke(slotRect, black, legalTarget ? 2 : 1);
      }
    }

    // Subtle row-capacity number left of the first slot (rows 0..3).
    if (firstCol > 0) {
      char rowCapBuf[toybox::kIntTextChars];
      std::snprintf(rowCapBuf, sizeof(rowCapBuf), "%d", cap);
      const int16_t labelX = static_cast<int16_t>(rightPane.x + firstCol * (tileSize + colGap) - 20);
      target.text(toybox::inkCentred(fui::makeRect(labelX, ry, 16, tileSize), toybox::kTileCut), rowCapBuf,
                  textStyle(toybox::kSmallFont, fui::TextAlign::Right));
    }

    // Arrow between Pattern Line and Wall (solid filled when row is complete).
    const int16_t ax = static_cast<int16_t>(rightPane.x + blockW + 3);
    const int16_t ay = static_cast<int16_t>(ry + tileSize / 2);
    const bool rowComplete = shownBoard.lineCount[r] == cap;
    if (rowComplete || legalTarget) {
      target.triangle(fui::Point{ax, static_cast<int16_t>(ay - 6)},
                      fui::Point{static_cast<int16_t>(ax + 8), ay},
                      fui::Point{ax, static_cast<int16_t>(ay + 6)}, black);
    } else {
      target.line(fui::Point{ax, static_cast<int16_t>(ay - 4)}, fui::Point{static_cast<int16_t>(ax + 6), ay}, 1, black);
      target.line(fui::Point{static_cast<int16_t>(ax + 6), ay}, fui::Point{ax, static_cast<int16_t>(ay + 4)}, 1, black);
    }

    // 5x5 Wall row.
    const int targetWallCol = legalTarget ? wallCol(r, model.selectedMotif) : -1;
    for (int c = 0; c < kWallSize; ++c) {
      const fui::Rect wRect =
          fui::makeRect(static_cast<int16_t>(wallLeft + c * (tileSize + colGap)), ry, tileSize, tileSize);
      const uint8_t motif = wallMotif(r, c);
      if (shownBoard.wallHas(r, c)) {
        drawMotifTile(screen, wRect, motif, false);
      } else {
        drawWallGhost(screen, wRect, motif, c == targetWallCol);
      }
    }
  }

  // --- RIGHT PANE: Floor Line -----------------------------------------------
  const int16_t floorTop = static_cast<int16_t>(gridTop + rowStep * 4 + tileSize + 14);
  const int16_t floorH = static_cast<int16_t>(rightPane.bottom() - floorTop);
  const fui::Rect floorBox = fui::makeRect(rightPane.x, floorTop, rightPane.width, floorH);
  layout.floorBox = floorBox;

  const bool floorHighlight = model.hasSelection && model.canAct && !model.viewingOpponent;
  target.fill(floorBox, white);
  if (floorHighlight) {
    drawDashedRect(screen, floorBox, 2);
  } else {
    target.stroke(floorBox, black, 1);
  }

  target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(floorBox.x + 8),
                                               static_cast<int16_t>(floorBox.y + 4), 220, 18),
                                 toybox::kTileCut),
              floorHighlight ? "FLOOR LINE  (TAP TO DROP)" : "FLOOR LINE",
              textStyle(toybox::kSmallFont, fui::TextAlign::Left));

  const int curPen = floorPenaltyForCount(shownBoard.floorCount);
  constexpr int kPenChars = toybox::kIntChars + toybox::literalChars("PENALTY -") + 2;
  char penBuf[kPenChars];
  if (curPen > 0) {
    std::snprintf(penBuf, sizeof(penBuf), "PENALTY -%d", curPen);
  } else {
    std::snprintf(penBuf, sizeof(penBuf), "PENALTY 0");
  }
  target.text(toybox::inkCentred(fui::makeRect(floorBox.x, static_cast<int16_t>(floorBox.y + 4),
                                               static_cast<int16_t>(floorBox.width - 8), 18),
                                 toybox::kTileCut),
              penBuf, textStyle(toybox::kSmallFont, fui::TextAlign::Right));

  const int16_t fSlotW = 54;
  const int16_t fGap = 8;
  const int16_t fTotalW = static_cast<int16_t>(kFloorCap * fSlotW + (kFloorCap - 1) * fGap);
  const int16_t fStartX = static_cast<int16_t>(floorBox.x + (floorBox.width - fTotalW) / 2);
  const int16_t fTile = 38;
  const int16_t fLabelY = static_cast<int16_t>(floorBox.y + 24);
  const int16_t fTileY = static_cast<int16_t>(floorBox.y + 42);

  for (int i = 0; i < kFloorCap; ++i) {
    const int16_t sx = static_cast<int16_t>(fStartX + i * (fSlotW + fGap));
    char pTxt[toybox::kUIntChars + 2];
    std::snprintf(pTxt, sizeof(pTxt), "-%u", static_cast<unsigned>(kFloorPenalties[i]));
    target.text(toybox::inkCentred(fui::makeRect(sx, fLabelY, fSlotW, 16), toybox::kTileCut), pTxt,
                textStyle(toybox::kSmallFont, fui::TextAlign::Center));

    const fui::Rect tRect = fui::makeRect(static_cast<int16_t>(sx + (fSlotW - fTile) / 2), fTileY, fTile, fTile);
    if (i < shownBoard.floorCount) {
      const uint8_t ft = shownBoard.floorTiles[i];
      if (ft == kFirstPlayerToken) {
        drawFirstPlayerToken(screen, tRect);
      } else if (ft < kMotifCount) {
        drawMotifTile(screen, tRect, ft, false);
      }
    } else {
      target.fill(tRect, white);
      target.stroke(tRect, black, 1);
    }
  }
}

// --- Round-End & Game-Over Summary ------------------------------------------

void buildRoundSummary(toybox::Screen& screen, const RoundSummaryModel& model) {
  if (model.game == nullptr) return;
  const Game& game = *model.game;
  const int mySeat = model.seat & 1;
  const int oppSeat = mySeat ^ 1;
  const char* oppName = (model.opponentShortName && model.opponentShortName[0]) ? model.opponentShortName : "AI";

  char headerTitle[36];
  char headerRight[36];
  if (model.isGameOver) {
    if (game.winner == static_cast<uint8_t>(mySeat)) {
      std::snprintf(headerTitle, sizeof(headerTitle), "YOU WIN!");
    } else if (game.winner == kWinnerDraw) {
      std::snprintf(headerTitle, sizeof(headerTitle), "DRAW GAME");
    } else {
      std::snprintf(headerTitle, sizeof(headerTitle), "%s WINS", oppName);
    }
    std::snprintf(headerRight, sizeof(headerRight), "FINAL  %u - %u", static_cast<unsigned>(game.players[mySeat].score),
                  static_cast<unsigned>(game.players[oppSeat].score));
  } else {
    std::snprintf(headerTitle, sizeof(headerTitle), "ROUND %u SCORED", static_cast<unsigned>(game.round));
    std::snprintf(headerRight, sizeof(headerRight), "%u - %u", static_cast<unsigned>(game.players[mySeat].score),
                  static_cast<unsigned>(game.players[oppSeat].score));
  }

  drawHeader(screen, headerTitle, headerRight);

  // Reserve bottom action bar first.
  const fui::Rect bottomBar = screen.takeBottom(toybox::kPillHeight, 10);
  const fui::Rect body = screen.body();
  auto& target = screen.target();
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);

  // Two side-by-side summary cards (YOU on left, OPPONENT on right).
  const int16_t cardGap = 16;
  const int16_t cardW = static_cast<int16_t>((body.width - cardGap) / 2);

  auto drawPlayerCard = [&](const fui::Rect& card, const int pSeat, const char* label) {
    const PlayerBoard& b = game.players[pSeat];
    target.stroke(card, black, 2);

    // Card header strip.
    const fui::Rect cap = fui::makeRect(card.x, card.y, card.width, 34);
    const bool isWinner = model.isGameOver && game.winner == static_cast<uint8_t>(pSeat);
    if (isWinner) {
      target.fill(cap, black);
    } else {
      target.stroke(cap, black, 1);
    }
    target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(cap.x + 10), cap.y,
                                                 static_cast<int16_t>(cap.width - 20), cap.height),
                                   toybox::kUiCut),
                label, textStyle(toybox::kUiFont, fui::TextAlign::Left, isWinner ? fui::Color::White : fui::Color::Black));

    constexpr int kPtsChars = toybox::kIntChars + toybox::literalChars(" PTS") + 2;
    char ptsBuf[kPtsChars];
    std::snprintf(ptsBuf, sizeof(ptsBuf), "%u PTS", static_cast<unsigned>(b.score));
    target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(cap.x + 10), cap.y,
                                                 static_cast<int16_t>(cap.width - 20), cap.height),
                                   toybox::kUiCut),
                ptsBuf,
                textStyle(toybox::kUiFont, fui::TextAlign::Right, isWinner ? fui::Color::White : fui::Color::Black));

    // Left half of card: Mini 5x5 Wall with newly tiled rows bracketed.
    const int16_t wallSize = 186;
    const fui::Rect wallRect =
        fui::makeRect(static_cast<int16_t>(card.x + 14),
                      static_cast<int16_t>(cap.bottom() + (card.height - cap.height - wallSize) / 2), wallSize, wallSize);
    drawMiniWall(screen, wallRect, b.wallMask, b.lastRoundPlacedMask);

    // Right half of card: Breakdown lines.
    const int16_t statsX = static_cast<int16_t>(wallRect.right() + 14);
    const int16_t statsW = static_cast<int16_t>(card.right() - 10 - statsX);
    int16_t sy = static_cast<int16_t>(cap.bottom() + 24);
    const int16_t lineStep = 30;

    auto statLine = [&](const char* text) {
      target.text(toybox::inkCentred(fui::makeRect(statsX, sy, statsW, 24), toybox::kTileCut), text,
                  textStyle(toybox::kSmallFont, fui::TextAlign::Left));
      sy = static_cast<int16_t>(sy + lineStep);
    };

    char line[36];
    std::snprintf(line, sizeof(line), "WALL: +%u", static_cast<unsigned>(b.lastRoundWallPts));
    statLine(line);
    std::snprintf(line, sizeof(line), "FLOOR: -%u", static_cast<unsigned>(b.lastRoundFloorPen));
    statLine(line);

    if (model.isGameOver) {
      const EndBonuses bon = computeEndBonuses(b.wallMask);
      sy = static_cast<int16_t>(sy + 8);
      std::snprintf(line, sizeof(line), "ROWS: +%d", bon.rows * kBonusFullRow);
      statLine(line);
      std::snprintf(line, sizeof(line), "COLS: +%d", bon.cols * kBonusFullCol);
      statLine(line);
      std::snprintf(line, sizeof(line), "SETS: +%d", bon.motifs * kBonusFullMotif);
      statLine(line);
    } else if (game.nextFirstPlayer == static_cast<uint8_t>(pSeat)) {
      sy = static_cast<int16_t>(sy + 18);
      statLine("FIRST NEXT ROUND");
    }
  };

  drawPlayerCard(fui::makeRect(body.x, body.y, cardW, body.height), mySeat, "YOU");
  drawPlayerCard(fui::makeRect(static_cast<int16_t>(body.x + cardW + cardGap), body.y, cardW, body.height), oppSeat,
                 oppName);

  // Bottom action buttons.
  fui::Rect actionBand = bottomBar;
  if (model.inLink && model.opponentFaceName && model.opponentFaceName[0]) {
    actionBand = linkui::withOpponentFace(screen, actionBand, model.opponentFaceName);
  }

  if (model.isGameOver) {
    const int16_t gap = 16;
    const int16_t half = static_cast<int16_t>((actionBand.width - gap) / 2);
    fui::ButtonProps menuBtn;
    menuBtn.label = model.inLink ? "LEAVE" : "MENU";
    menuBtn.action = ActionBackToMenu;
    menuBtn.styles = toybox::rowStyles();
    screen.button(menuBtn, fui::makeRect(actionBand.x, actionBand.y, half, actionBand.height));

    fui::ButtonProps againBtn;
    againBtn.label = "PLAY AGAIN";
    againBtn.action = ActionPlayAgain;
    screen.button(againBtn,
                  fui::makeRect(static_cast<int16_t>(actionBand.x + half + gap), actionBand.y, half, actionBand.height));
  } else {
    fui::ButtonProps nextBtn;
    if (model.waitingForOpponentDeal) {
      nextBtn.label = "WAITING FOR DEAL";
      nextBtn.action = fui::NO_ACTION;
      nextBtn.styles = toybox::disabledButtonStyles();
    } else {
      nextBtn.label = "NEXT ROUND";
      nextBtn.action = ActionNextRound;
    }
    screen.button(nextBtn, actionBand);
  }
}

// --- Paged HOW TO PLAY Guide ------------------------------------------------

void buildHowTo(toybox::Screen& screen, const HowToModel& model) {
  const int page = model.page < 0 ? 0 : (model.page >= kHowToPages ? kHowToPages - 1 : model.page);
  char counter[toybox::kOfCounterChars];
  std::snprintf(counter, sizeof(counter), "%d OF %d", page + 1, kHowToPages);
  drawHeader(screen, "HOW TO PLAY", counter);

  // Bottom navigation bar: PREV | page dots | NEXT (or DONE on last page).
  const fui::Rect navBar = screen.takeBottom(48, 8);
  const fui::Rect body = screen.body();
  auto& target = screen.target();
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);

  const int16_t navBtnW = 140;
  fui::ButtonProps prevBtn;
  prevBtn.label = "PREV";
  prevBtn.action = page > 0 ? static_cast<fui::ActionId>(ActionHowToPrev) : fui::NO_ACTION;
  prevBtn.styles = page > 0 ? toybox::rowStyles() : toybox::disabledStepperStyles();
  screen.button(prevBtn, fui::makeRect(navBar.x, navBar.y, navBtnW, navBar.height));

  fui::ButtonProps nextBtn;
  nextBtn.label = page + 1 < kHowToPages ? "NEXT" : "DONE";
  nextBtn.action = ActionHowToNext;
  screen.button(nextBtn, fui::makeRect(static_cast<int16_t>(navBar.right() - navBtnW), navBar.y, navBtnW, navBar.height));

  // Page indicator squares centered between Prev and Next.
  const int16_t dotSize = 10;
  const int16_t dotGap = 12;
  const int16_t dotsW = static_cast<int16_t>(kHowToPages * dotSize + (kHowToPages - 1) * dotGap);
  int16_t dx = static_cast<int16_t>(navBar.x + (navBar.width - dotsW) / 2);
  const int16_t dy = static_cast<int16_t>(navBar.y + (navBar.height - dotSize) / 2);
  for (int i = 0; i < kHowToPages; ++i) {
    const fui::Rect dot = fui::makeRect(dx, dy, dotSize, dotSize);
    if (i == page) {
      target.fill(dot, black);
    } else {
      target.stroke(dot, black, 2);
    }
    dx = static_cast<int16_t>(dx + dotSize + dotGap);
  }

  auto heading = [&](const int16_t y, const char* text) {
    target.text(toybox::inkCentred(fui::makeRect(body.x, static_cast<int16_t>(body.y + y), body.width, 30), toybox::kUiCut),
                text, textStyle(toybox::kUiFont, fui::TextAlign::Center));
  };
  auto line = [&](const int16_t y, const char* text) {
    target.text(toybox::inkCentred(fui::makeRect(body.x, static_cast<int16_t>(body.y + y), body.width, 22), toybox::kTileCut),
                text, textStyle(toybox::kSmallFont, fui::TextAlign::Center));
  };

  switch (page) {
    case 0: {
      heading(4, "THE FIVE AZULEJO MOTIFS");
      const int16_t tile = 58;
      const int16_t gap = 46;
      const int16_t totalW = static_cast<int16_t>(kMotifCount * tile + (kMotifCount - 1) * gap);
      int16_t tx = static_cast<int16_t>(body.x + (body.width - totalW) / 2);
      const int16_t ty = static_cast<int16_t>(body.y + 58);
      for (int m = 0; m < kMotifCount; ++m) {
        drawMotifTile(screen, fui::makeRect(tx, ty, tile, tile), static_cast<uint8_t>(m), false);
        target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(tx - 16), static_cast<int16_t>(ty + tile + 10),
                                                     static_cast<int16_t>(tile + 32), 20),
                                       toybox::kTileCut),
                    motifName(static_cast<uint8_t>(m)), textStyle(toybox::kSmallFont, fui::TextAlign::Center));
        tx = static_cast<int16_t>(tx + tile + gap);
      }
      line(184, "100 TILES IN THE BAG (20 OF EACH MOTIF).");
      line(214, "DRAFT TILES INTO PATTERN LINES TO DECORATE YOUR 5X5 WALL.");
      line(244, "EACH WALL ROW AND COLUMN HOLDS ALL 5 MOTIFS ONCE.");
      line(284, "TAP ANYWHERE ON A FACTORY OR CENTER TO PICK TILES.");
      break;
    }
    case 1: {
      heading(4, "DRAFTING: FACTORIES VS CENTER");
      // Visual diagram: Factory dish -> Center Pool + [1] token.
      const int16_t dy = static_cast<int16_t>(body.y + 52);
      const fui::Rect dish = fui::makeRect(static_cast<int16_t>(body.x + 140), dy, 96, 96);
      target.stroke(dish, black, 2);
      drawMotifTile(screen, fui::makeRect(static_cast<int16_t>(dish.x + 8), static_cast<int16_t>(dish.y + 8), 38, 38), 0, true);
      drawMotifTile(screen, fui::makeRect(static_cast<int16_t>(dish.x + 50), static_cast<int16_t>(dish.y + 8), 38, 38), 0, true);
      drawMotifTile(screen, fui::makeRect(static_cast<int16_t>(dish.x + 8), static_cast<int16_t>(dish.y + 50), 38, 38), 1, false);
      drawMotifTile(screen, fui::makeRect(static_cast<int16_t>(dish.x + 50), static_cast<int16_t>(dish.y + 50), 38, 38), 3, false);

      target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(dish.right() + 18), static_cast<int16_t>(dy + 34), 64, 28),
                                     toybox::kUiCut),
                  "->", textStyle(toybox::kUiFont, fui::TextAlign::Center));

      const fui::Rect cbox = fui::makeRect(static_cast<int16_t>(dish.right() + 100), dy, 260, 96);
      target.stroke(cbox, black, 2);
      drawFirstPlayerToken(screen, fui::makeRect(static_cast<int16_t>(cbox.x + 22), static_cast<int16_t>(cbox.y + 26), 44, 44));
      drawMotifTile(screen, fui::makeRect(static_cast<int16_t>(cbox.x + 96), static_cast<int16_t>(cbox.y + 26), 44, 44), 1, false);
      drawMotifTile(screen, fui::makeRect(static_cast<int16_t>(cbox.x + 170), static_cast<int16_t>(cbox.y + 26), 44, 44), 3, false);

      line(172, "PICK ALL TILES OF ONE MOTIF FROM ANY FACTORY OR THE CENTER.");
      line(202, "UNPICKED TILES FROM A FACTORY SLIDE INTO THE CENTER POOL.");
      line(238, "FIRST PLAYER TO TAKE FROM CENTER ALSO TAKES THE [1] TOKEN:");
      line(268, "IT DROPS ONTO YOUR FLOOR LINE (-1) AND YOU START NEXT ROUND.");
      break;
    }
    case 2: {
      heading(4, "PATTERN LINES & FLOOR LINE");
      // Mini pattern lines illustration (rows 1..3) + floor penalties.
      const int16_t px = static_cast<int16_t>(body.x + 180);
      const int16_t py = static_cast<int16_t>(body.y + 46);
      for (int r = 0; r < 3; ++r) {
        const int16_t ry = static_cast<int16_t>(py + r * 36);
        for (int s = 0; s <= r; ++s) {
          const int col = 2 - s;
          const fui::Rect slot = fui::makeRect(static_cast<int16_t>(px + col * 34), ry, 30, 30);
          if (r == 0 || (r == 1 && s < 2) || (r == 2 && s < 1)) {
            drawMotifTile(screen, slot, static_cast<uint8_t>(r), false);
          } else {
            target.stroke(slot, black, 2);
          }
        }
      }
      // Floor penalty strip to the right.
      const int16_t fx = static_cast<int16_t>(px + 150);
      const int16_t fy = static_cast<int16_t>(py + 28);
      for (int i = 0; i < kFloorCap; ++i) {
        const fui::Rect fslot = fui::makeRect(static_cast<int16_t>(fx + i * 38), fy, 34, 44);
        target.stroke(fslot, black, 1);
        char p[toybox::kUIntChars + 2];
        std::snprintf(p, sizeof(p), "-%u", static_cast<unsigned>(kFloorPenalties[i]));
        target.text(toybox::inkCentred(fslot, toybox::kTileCut), p, textStyle(toybox::kSmallFont, fui::TextAlign::Center));
      }

      line(174, "PLACE ALL PICKED TILES ON ONE PATTERN LINE (LENGTH 1 TO 5).");
      line(204, "A LINE MUST BE EMPTY OR HOLD THE SAME MOTIF,");
      line(232, "AND THAT WALL ROW MUST NOT ALREADY HAVE THAT MOTIF.");
      line(266, "EXTRA TILES (OR UNWANTED PICKS) DROP TO YOUR FLOOR LINE.");
      line(294, "PENALTIES: -1, -1, -2, -2, -2, -3, -3  (SCORE NEVER BELOW 0).");
      break;
    }
    case 3: {
      heading(4, "WALL TILING & ADJACENCY SCORING");
      // Mini wall diagram showing a cross placement scoring 3 + 2 = 5.
      uint8_t sampleWall[kWallSize] = {0b00100, 0b01110, 0b00000, 0b00000, 0b00000};
      drawMiniWall(screen, fui::makeRect(static_cast<int16_t>(body.x + 80), static_cast<int16_t>(body.y + 52), 160, 160),
                   sampleWall, 0b00010);

      const int16_t rx = static_cast<int16_t>(body.x + 280);
      const int16_t rw = static_cast<int16_t>(body.width - 290);
      auto rline = [&](const int16_t y, const char* text) {
        target.text(toybox::inkCentred(fui::makeRect(rx, static_cast<int16_t>(body.y + y), rw, 22), toybox::kTileCut),
                    text, textStyle(toybox::kSmallFont, fui::TextAlign::Left));
      };
      rline(56, "WHEN FACTORIES & CENTER EMPTY,");
      rline(82, "EACH FULL LINE MOVES 1 TILE TO");
      rline(108, "THE WALL (TOP TO BOTTOM).");
      rline(146, "ISOLATED TILE:  +1 POINT");
      rline(174, "ONE LINE RUN:   LENGTH OF RUN");
      rline(202, "BOTH H + V RUN: SUM OF BOTH!");
      line(252, "EXAMPLE: 3 ACROSS + 2 DOWN = +5 POINTS FOR ONE TILE.");
      line(282, "INCOMPLETE LINES STAY FOR NEXT ROUND; FLOOR CLEARS.");
      break;
    }
    case 4: {
      heading(4, "GAME END & FINAL BONUSES");
      const int16_t boxY = static_cast<int16_t>(body.y + 54);
      const int16_t boxW = 220;
      const int16_t boxH = 110;
      const int16_t gap = 24;
      const int16_t startX = static_cast<int16_t>(body.x + (body.width - boxW * 3 - gap * 2) / 2);

      auto bonusCard = [&](const int idx, const char* pts, const char* what, const char* sub) {
        const fui::Rect r = fui::makeRect(static_cast<int16_t>(startX + idx * (boxW + gap)), boxY, boxW, boxH);
        target.stroke(r, black, 2);
        target.text(toybox::inkCentred(fui::makeRect(r.x, static_cast<int16_t>(r.y + 10), r.width, 40), toybox::kDisplayCut),
                    pts, textStyle(toybox::kDisplayFont, fui::TextAlign::Center));
        target.text(toybox::inkCentred(fui::makeRect(r.x, static_cast<int16_t>(r.y + 58), r.width, 22), toybox::kTileCut),
                    what, textStyle(toybox::kSmallFont, fui::TextAlign::Center));
        target.text(toybox::inkCentred(fui::makeRect(r.x, static_cast<int16_t>(r.y + 80), r.width, 20), toybox::kTileCut),
                    sub, textStyle(toybox::kSmallFont, fui::TextAlign::Center));
      };
      bonusCard(0, "+2", "COMPLETE ROW", "ALL 5 ACROSS");
      bonusCard(1, "+7", "COMPLETE COLUMN", "ALL 5 DOWN");
      bonusCard(2, "+10", "COMPLETE MOTIF", "ALL 5 OF ONE TYPE");

      line(196, "THE GAME ENDS AFTER ANY ROUND WHERE SOMEONE");
      line(224, "COMPLETES AT LEAST ONE HORIZONTAL ROW OF 5.");
      line(260, "HIGHEST TOTAL SCORE WINS.");
      line(288, "TIEBREAKER: MOST COMPLETE HORIZONTAL ROWS.");
      break;
    }
  }
}

}  // namespace azului
