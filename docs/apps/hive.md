# Hive

Base 5 Bugs -- 11 pieces per player, no board, one living hex cluster. White
and Black place and maneuver their insects to surround the opponent's Queen Bee
on all six neighboring hexes. Solo against a deterministic alpha-beta AI at
three levels, two people on one device, or two devices in a room over Play
Nearby.

## Official Base Rules Implemented

- **Piece inventory (22 total, 11 per side):** 1 Queen Bee, 2 Beetles, 3
  Grasshoppers, 2 Spiders, and 3 Soldier Ants.
- **Opening & placement:** White moves first and places at `(0, 0)`. Black
  places on any of the six adjacent hexes on turn 2. From turn 3 onward, new
  placements must touch at least one friendly top piece and zero opponent top
  pieces. A Beetle stack counts as the color of its topmost piece.
- **Queen by Turn 4:** Each player must place their Queen Bee by their 4th turn
  (when `turnsTaken == 3`). No piece on the board may move until its owner's
  Queen has been placed.
- **One Hive rule:** Lifting a ground-level piece (`level == 0`) is illegal if
  it splits the remaining occupied hexes into two or more disconnected
  components. Articulation points are computed via iterative Tarjan DFS over the
  occupied hex graph (at most 22 vertices). Beetles stacked on top of other
  pieces (`level > 0`) never break the hive when moving off a stack.
- **Freedom to Move (Gate rule):**
  - Ground-level sliding pieces (Queen, Spider, Ant, and ground-to-ground
    Beetles) must have exactly one of the two shared flanking hexes occupied on
    every step: two occupied flanks form a blocked gate, and zero occupied
    flanks would detach from the hive mid-slide.
  - Beetles moving at height (`originH > 0` or `destH > 0`) respect the official
    elevated gate rule: blocked if and only if both shared flanks are strictly
    taller than `max(originH, destH)`.
- **Bug movements:**
  - **Queen Bee:** 1 ground-slide step.
  - **Beetle:** 1 step on ground or climbing up/across/down stacks (up to height
    5 cleanly; pins covered bugs and takes over the hex's color).
  - **Grasshopper:** jumps in a straight axial line over 1 or more occupied
    hexes to the first empty hex, crossing gates and stacks freely.
  - **Spider:** exactly 3 non-backtracking ground-slide steps.
  - **Soldier Ant:** any number of ground-slide steps around the connected hive
    perimeter.
- **Forced pass & win/draw:** Passing is legal only when zero placement or
  movement moves exist. Two consecutive forced passes end in a draw. Surrounding
  the opponent's Queen on all 6 neighbors wins (even if the Queen is covered by
  a Beetle). Simultaneous surround of both Queens or 3-fold repetition of a
  translation-invariant position ends in a draw.

## Architecture & Files

| File | Responsibility |
| ---- | -------------- |
| `src/apps_local/hive/HiveCore.{h,cpp}` | Freestanding rules engine, Tarjan articulation points, exact move generation, 176-byte wire-safe `hive::Game` state |
| `src/apps_local/hive/HiveAi.{h,cpp}` | Deterministic iterative-deepening negamax / alpha-beta search with bounded node budgets and stack-safe `Workspace` |
| `src/apps_local/hive/HiveSave.{h,cpp}` | Versioned checkpointed persistence (`/.crosspoint/hive.sav`) for W/L/D stats, settings, ornament silhouette, and mid-game resume |
| `src/apps_local/hive/HiveIcons.h` | Local 32x32 shelf honeycomb icon and 24x24 1-bit insect silhouettes (does not modify `ToyboxIcons.h`) |
| `src/apps_local/hive/HiveScreens.{h,cpp}` | Freestanding Toybox screen builders (Menu, Settings, Board, Result, 5-page visual `HOW TO PLAY`) and shared hex geometry |
| `src/apps_local/hive/HiveActivity.{h,cpp}` | Thin `linkplay::LinkActivity` host wiring renderer, input, deferred AI search, storage, and shelf |

## Wire State & Play Nearby

`GameId::Hive` is `0x0D01` in `src/apps_local/link/LinkPlay.h`.

`hive::Game` is **176 bytes** (under linkplay's 192-byte packet ceiling),
`std::is_trivially_copyable`, and `std::has_unique_object_representations`
(zero padding bytes):

- `pieces[22]` (`66` bytes): `(q, r, level)` for each fixed bug ID (`0..10`
  White, `11..21` Black; `level = -1` in reserve, `0..4` on board).
- Turn/meta fields (`14` bytes): `toMove`, `winner`, `whiteTurns`, `blackTurns`,
  `ply`, last-move coordinates/piece/type, and repetition ring counters.
- `history[24]` (`96` bytes): canonical translation-invariant 32-bit position
  hashes for 3-fold repetition detection across both devices.

Coordinates automatically recenter whenever any piece drifts beyond `+/-48`,
preventing `int8_t` overflow across arbitrarily long games.

## Solo AI

`HiveAi` runs iterative-deepening negamax with alpha-beta pruning and
incremental move ordering (PV move, enemy Queen threats, Beetle climbs onto
Queen, defensive Queen escapes, and piece development). All per-ply move lists
live in a single `hiveai::Workspace` (~13.8 KB) allocated once in `onEnter()`
via `makeUniqueNoThrow` and freed in `onExit()`, keeping ESP32 task stack usage
minimal. If allocation fails, `chooseMove` falls back to a stack-safe 1-ply
heuristic scan.

| Level | Max Depth | Node Budget | Jitter |
| ----- | --------- | ----------- | ------ |
| `EASY` | 1 | 260 | +/-45 (non-mate only) |
| `MEDIUM` | 2 | 1,600 | +/-8 |
| `HARD` | 3 | 7,500 | 0 |

The evaluation weighs non-linear Queen surround counts, Beetle control on or
adjacent to enemy Queens, mobile vs. pinned pieces (via Tarjan articulation
points and stack coverage), and deployment balance. In `HiveActivity`, AI turns
are deferred by one loop pass after a human move so the e-ink panel repaints
the human move and `THINKING...` first.

## Small-Screen Ergonomics & Controls

- **High-contrast 1-bit tiles:** Black pieces are solid black hexagons with a
  1px white separation seam and white insect icons; White pieces are paper-white
  hexagons with heavy 4px black walls and black icons.
- **Auto-fit & Panning:** Flat-top hexes auto-center and auto-fit inside the
  board viewport from `a = 19` (76px wide) down to a legible floor of `a = 11`
  (44px wide). A compact `< ^ v > CTR` bar lets players pan and recenter when
  the hive grows wide.
- **Two-tap Aim & Confirm:** When hexes shrink to `a <= 13` (<= 52px wide),
  tapping a legal destination aims at it first (`TAP AGAIN TO CONFIRM`) and a
  second tap commits, preventing fingertip mis-taps.
- **Stacking Visibility:** Stacks of height >= 2 draw an `x2`/`x3`/`x4` badge at
  the top-right vertex and a `WQ`/`BQ` badge at the bottom-left whenever a Queen
  is covered. Tapping any stack displays its layers top-to-bottom in the status
  strip (`STACK: BB WQ`).
- **Built-in Guide:** A 5-page illustrated `HOW TO PLAY` guide (Goal, Placing &
  Queen-by-Turn-4, One Hive & Gate Rule, All 5 Bugs, Stacking & Controls) is
  reachable from both the front-door menu and the mid-game `RULES` header chip.

## Verification

- Host suites (`host-tests/hive/run.sh`):
  - `test_hive`: rules unit tests (openings, Queen-by-turn-4, Tarjan vs. BFS
    articulation points, ground and elevated Beetle gates, continuity, all 5
    bugs, stacking/covered Queen, forced pass, 3-fold repetition, recentering),
    AI tactics + 200-game self-play soak, and save round-trips.
  - `test_hivelink`: wire-state round-trip and full game soak over a hostile
    link (25% loss, 20% duplication, 60ms jitter).
  - `test_hivescreens`: freestanding screen builds on 480x800 and 552x768,
    zero interaction overflow, strict ASCII checks, hex geometry round-trips,
    and control hit-testing.
- Firmware build: `python -m platformio run -e sticky`.
