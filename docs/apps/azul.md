# Azul

Two-player **Azul** for CrossPlay in Landscape (`800x480`), supporting Solo vs AI (`EASY` / `MEDIUM` / `HARD`) and 2-Player **Play Nearby** over `LinkPlay`.

## Rules Implemented

- **100 Tiles (5 Azulejo Motifs x 20 each):** Designed as five unmistakable 1-bit monochrome geometric motifs with no color reliance:
  1. **STAR** -- solid black tile with bold white 4-point Azulejo compass star
  2. **DIAMOND** -- white tile with bold filled black diamond and center pip
  3. **STRIPE** -- bold 45-degree diagonal Azulejo bands
  4. **CROSS** -- heavy Greek cross with four corner dots
  5. **CHECKER** -- crisp 3x3 quincunx mosaic
- **5 Factory Displays & Center Pool:** Each round draws 4 tiles per factory from the bag (automatically refilling from the box lid when the bag empties). The Center Pool begins every round with the First-Player `[1]` token.
- **Factory Offer Phase:** On your turn, pick all tiles of one motif from either a Factory (moving its remaining tiles to the Center) or the Center (the first player to draft from Center takes the `[1]` token onto their Floor Line and goes first next round). Place all drafted tiles onto one Pattern Line (capacity 1..5) that is empty or holds the same motif and whose Wall row does not already contain that motif; overflow tiles (or tiles placed directly on the Floor) drop to the Floor Line (`-1, -1, -2, -2, -2, -3, -3`), with overflow past slot 7 returning to the box lid.
- **Wall-Tiling & Adjacency Scoring:** When all factories and the center empty, completed Pattern Lines tile onto the cyclic 5x5 Wall from top to bottom. Each placed tile scores `+1` if isolated, or the sum of its contiguous horizontal and vertical runs (counting the placed tile in both when it joins both axes). Floor penalties subtract at round end, clamped at `0`.
- **Game End & Bonuses:** Triggered at the end of any round in which either player completes a full horizontal row of 5 on their Wall. Final bonuses award **+2** per complete horizontal row, **+7** per complete vertical column, and **+10** per complete set of all 5 tiles of one motif. Ties break on most complete horizontal rows.

## Landscape Layout & Ergonomics

`AzulActivity` switches to `LandscapeCounterClockwise` (`800x480`) in `onEnter()` and restores `Portrait` in `onExit()`, using a slim `56px` Toybox header band (`azului::kHeaderBand`).

- **Header Band:** Round title, live scoreline, `[OPPONENT]`/`[YOURS]` board toggle chip, and `[?]` mid-game `HOW TO PLAY` guide chip.
- **Left Pane (`~306px`):** 5 staggered Factory dishes (2x2 tiles), grouped Center Pool with `[1]` token and motif count badges (`X2`, `X3`), and a status strip (carrying the opponent's avatar face via `linkui::withOpponentFace` during Play Nearby matches).
- **Right Pane (`450px`):** 5 Pattern Lines beside the 5x5 Wall (`42x42` tiles, with faint motif hints on empty Wall cells and corner-bracket previews for the selected motif) plus the 7-slot Floor Line below.
- **Two-Tap Drafting:** Tap any motif in a Factory or Center -> valid Pattern Lines and Floor Line highlight with dashed frames -> tap a highlighted row or Floor to place.
- **Round Summary Beat:** Between rounds, both boards display side-by-side mini 5x5 Walls with newly tiled rows bracketed and exact `WALL` / `FLOOR` breakdowns before dealing the next round.
- **Front-Door Menu:** Shows W/L record, best score, in-place AI difficulty selector, `RESUME` when a solo game is in progress, `PLAY NEARBY`, `HOW TO PLAY`, and a corner-bracketed 5x5 Azulejo Wall ornament carrying your live or most recent finished wall.

## Architecture

| File | Responsibility |
| --- | --- |
| `src/apps_local/azul/AzulCore.{h,cpp}` | Freestanding rules, tile conservation, exact scoring, link-turn resolver, and 108-byte trivially copyable zero-padded `azul::Game` wire state |
| `src/apps_local/azul/AzulAi.{h,cpp}` | Freestanding Easy / Medium / Hard AI (projected wall scoring, column/motif progression, floor avoidance, hate-drafting, and 2-ply Hard lookahead) |
| `src/apps_local/azul/AzulSave.{h,cpp}` | Freestanding versioned text save (`/.crosspoint/azul.sav`) for record, high score, ornament wall, and mid-game solo resume |
| `src/apps_local/azul/AzulIcons.h` | Local 32x32 1-bpp `freeink::Icon` for the Games shelf |
| `src/apps_local/azul/AzulScreens.{h,cpp}` | Freestanding Toybox screen builders (`buildMenu`, `buildBoard`, `buildRoundSummary`, `buildHowTo`) and shared `BoardLayout::hitTest` |
| `src/apps_local/azul/AzulActivity.{h,cpp}` | Thin `linkplay::LinkActivity` adapter (`GameId::Azul = 0x0F01`), Landscape orientation lifecycle, deferred AI turn, `SurfaceGate`, and atomic SD saves |

## Verification

- **Host tests:** `host-tests/azul/` (`test_azul.cpp`, `test_azullink.cpp`, `test_azulscreens.cpp`) cover factory/center drafting, First-Player token, pattern-line legality and floor overflow, exact adjacency scoring (isolated, horizontal, vertical, cross, top-to-bottom chaining), bag refill from lid, end-game bonuses and tiebreaker, score floor at 0, AI full-game soak, wire round-trip and hostile `LinkPlay` soak, save round-trip, and screen hit-testing.
- **Firmware build:** `python -m platformio run -e sticky`.
