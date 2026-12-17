# Custom CrossPlay Apps for Seeed reTerminal Sticky -- Project Document

> **Goal:** Run custom interactive apps on a **Seeed reTerminal Sticky** alongside [CrossPlay](https://github.com/ma-r-s/crossplay) without falling behind upstream updates -- starting with a cleanly isolated fork today, and working toward an **SD-card dynamic app loader** that can be upstreamed into CrossPlay so no permanent fork is needed.

---

## 1. Current State -- What Has Been Set Up (Phase 1)

### Repository & Branch Topology

| Item | Value |
|---|---|
| Upstream CrossPlay | `https://github.com/ma-r-s/crossplay` (`upstream` remote, trunk `xteink`) |
| Personal Fork | `https://github.com/mattbat/crossplay` (`origin` remote, default branch `custom`) |
| Local Clone | `C:\Users\matth\repos\crossplay` (includes `freeink-sdk` and `lucide` submodules) |
| Mirror Branch | `xteink` -- pure fast-forward mirror of `upstream/xteink` (never commit here) |
| Working Branch | `custom` -- holds all custom apps, scripts, docs, and the minimal seams |

### Isolation Strategy (Two Minimal Seams)

CrossPlay itself stays maintainable against upstream [CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader) by keeping its apps inside `src/apps_local/`. This fork applies the exact same discipline one level down so upstream CrossPlay merges stay conflict-free:

- **Files you own (never touched by CrossPlay):**
  - `src/apps_custom/CustomShelf.h` -- registry for the third Home folder (**My Apps**)
  - `src/apps_custom/hello/HelloCustomActivity.{h,cpp}` -- starter app (`HELLO STICKY`)
  - `src/apps_custom/README.md` -- quick-start guide
  - `scripts_custom/sync-crossplay.{cmd,ps1}` -- dry-run & apply upstream sync helper
  - `scripts_custom/wifi-flash.{cmd,ps1}` -- Windows LAN Developer Mode wireless flasher
  - `.github/workflows/custom-sticky-release.yml` -- cloud build & GitHub Release OTA pipeline for `gh_release_sticky`
  - `docs_custom/PROJECT.md` -- this document
- **CrossPlay files modified (2 files total):**
  1. `src/apps_local/Shelf.cpp` (+3 lines): `#include "../apps_custom/CustomShelf.h"` and one third row in `kFolders[]` using `UIIcon::Blocks` (already defined in `BaseTheme.h` and `LyraTheme.cpp`, and within `ShelfState.h`'s `MAX_FOLDERS = 4`). No theme, Home layout, or `platformio.ini` edits are required.
  2. `src/network/ReleaseSources.h` (1 URL): redirects on-device **Check for Updates** to `https://api.github.com/repos/mattbat/crossplay/releases/latest` so upstream CrossPlay OTA updates do not overwrite your custom firmware.

### Workflows Already Implemented

1. **Pulling CrossPlay Updates:**
   ```powershell
   .\scripts_custom\sync-crossplay.cmd          # preview incoming commits & file overlap
   .\scripts_custom\sync-crossplay.cmd -Apply   # fast-forward xteink, merge into custom, update submodules
   ```
2. **Cloud Builds & On-Device Wi-Fi OTA:**
   - Pushing a 3-part CalVer tag (`v2026.12.1`, `v2026.12.2`, …) or running **Custom Sticky Release** via `workflow_dispatch` builds `gh_release_sticky` on GitHub Actions, runs CrossPlay's `stack_budget.py`, verifies the `CROSSPOINT-BOARD-V1:sticky;` board tag and embedded version, and publishes `firmware-sticky.bin` to GitHub Releases.
   - CalVer `vYYYY.MM.N` satisfies `OtaUpdater::isUpdateNewer()`'s 3-integer semver check (`sscanf("%d.%d.%d")`), never collides with upstream CrossPlay's `v1.x.y` tags, and avoids editing `platformio.ini` in git.
   - Upstream CrossPlay/CrossPoint workflows are disabled on GitHub (files kept untouched for clean merges) so they don't burn Actions minutes.
3. **Local LAN Wireless Flashing (No Cable):**
   - Enable **Settings → System → Developer Mode** on the Sticky, then run:
     ```powershell
     .\scripts_custom\wifi-flash.cmd -Ip <sticky-ip> -Pair <6-digit-code> -Firmware .\firmware-sticky.bin
     ```
   - Validates ESP32 `0xE9` magic and `CROSSPOINT-BOARD-V1:sticky;` board tag before uploading.

---

## 2. Target Architecture -- Dynamically Loaded SD-Card Apps (Phase 2)

### The Problem with Compiled-In Custom Apps

Even with a clean 2-file fork seam, every new app or tweak still requires:
- compiling a ~6–7 MB ESP32-S3 firmware image,
- shipping a new release / flashing an OTA partition, and
- maintaining a personal fork of CrossPlay indefinitely.

### The Ideal End State

Embed a **single, compact, sandboxed SD-Card App Loader** directly into CrossPlay so that:
1. Users run **stock upstream CrossPlay** (no personal fork required).
2. Adding, updating, or sharing a custom app is as simple as copying a folder onto the SD card (or uploading it via CrossPlay's built-in Wi-Fi File Transfer) -- **zero firmware rebuild, zero reboot**.
3. CrossPlay's own built-in C++ apps remain untouched, while community/personal apps live cleanly on the SD card just like books, fonts, wallpapers, and SD plugins already do.

### Runtime Options Evaluated for ESP32-S3 (Seeed Sticky / X4 Pro / PaperMono / EEGO A4)

All primary CrossPlay targets are **ESP32-S3 with 8 MB PSRAM** and (except Picco) two ~7.94 MB OTA app slots (`partitions.csv`).

| Option | Flash Cost | RAM / Execution | App Language | Safety & Isolation | Upstream Fit |
|---|---|---|---|---|---|
| **Lua 5.4** *(Recommended)* | ~180 KB | VM heap in PSRAM (512 KB–2 MB) | Lua (plain text `.lua`) | High -- sandboxed VM, instruction watchdog, error screen | **Best** -- zero toolchain for end users; upload `.lua` over Wi-Fi File Transfer |
| **WebAssembly (`wasm3`)** | ~100–120 KB | Linear memory in PSRAM | C, C++, Rust, Zig, AssemblyScript | High -- sandboxed linear memory, clean traps | Strong -- great for compiled/multi-language apps, requires PC compiler per app |
| **ESP-IDF ELF Loader (`esp_elf_loader`)** | ~40 KB | Internal IRAM only (tight) | C / C++ | Low -- bad pointer crashes/reboots device; ABI breaks across releases | Poor -- fragile across firmware updates and IRAM-constrained |

> **Recommendation:** **Lua 5.4** (with a strict, versioned C host API) gives the lowest friction for both authors and end users -- apps are readable plain-text files editable on any machine and uploadable straight over CrossPlay's web File Manager. If compiled-language support is desired later, the exact same Host API contract can back a `wasm3` runner.

### Proposed SD-Card App Package Format

Discovery scans `/custom_apps/<slug>/` (or `/apps/<slug>/`, mirroring how `/plugins/<name>/` works in `docs/sd-plugins.md`):

```text
/apps/<slug>/
  manifest.json    # title (<=24 chars), api_version, author, version, permissions, icon
  main.lua         # app entry point (on_enter, on_input, on_render, on_exit)
  icon.bin         # optional 32x32 1-bit upright icon (falls back to default Lucide mark)
  data/            # sandboxed read/write directory owned by this app
```

Example `manifest.json`:
```json
{
  "title": "HABIT TRACKER",
  "api_version": 1,
  "version": "1.0.0",
  "icon": "check-square",
  "orientation": "portrait",
  "permissions": ["storage"]
}
```

### Proposed Stable Host API (`api_version: 1`)

A small, e-ink-native API designed around CrossPlay's existing `GfxRenderer`, `Toybox`, `MappedInputManager`, and `HalStorage` -- intentionally **hardware-agnostic** (deriving layout from `display.width()` / `display.height()` rather than hardcoding 480×800 so apps work on X4 Pro, Sticky, PaperMono, and EEGO A4 alike):

| Module | Functions | Notes |
|---|---|---|
| `display` | `width()`, `height()`, `clear()`, `text(x, y, str, opts)`, `rect()`, `fill_rect()`, `line()`, `circle()`, `header(title)`, `flush(mode)` | Maps directly onto `GfxRenderer` + `Toybox` metrics/fonts; supports fast partial & full e-ink refresh |
| `input` | Callbacks: `on_tap(x, y)`, `on_swipe(dir)`, `on_button(btn)` | Back swipe / Back button exits via `shelf::leave()` unless app intercepts for an in-app subview (with long-press/edge fallback) |
| `storage` | `read(path)`, `write(path, data)`, `list()`, `delete(path)` | Strictly jailed to `/apps/<slug>/data/` (path-traversal rejected) |
| `device` | `battery_pct()`, `time()`, `beep(freq, ms)`, `board_name()` | `beep()` is a clean no-op on boards without a buzzer (e.g. X4 Pro) |
| `net` *(opt-in)* | `http_get(url, headers)`, `http_post(url, body, headers)` | Only exposed when `"permissions": ["network"]` is declared; reuses CrossPlay's `HttpDownloader` / Wi-Fi flow |

### Lifecycle, Memory & Crash Safety

1. **Allocate in `onEnter()`, free in `onExit()`:** Matches CrossPlay's reader resource protocol -- the Lua VM lives in a PSRAM allocator pool created when launching an SD app and completely destroyed on exit, leaving **0 bytes** of RAM overhead when reading or playing built-in games.
2. **Instruction-count / time watchdog:** A Lua debug hook (`LUA_MASKCOUNT`) aborts any runaway loop (e.g. >500k VM instructions in a single callback) and shows a friendly error screen instead of triggering the ESP32 task watchdog.
3. **Graceful error handling:** Syntax errors, runtime errors, and OOM conditions display the message + line number on the e-ink screen with a **Back** prompt returning cleanly to the Shelf via `shelf::leave()`.
4. **Wake-from-sleep resume:** Reuses CrossPlay's `shelf::rememberForWake()` / `shelf.cfg` mechanism so waking the Sticky reopens the active SD app cleanly (with fallback to Home if the card was removed or the app folder was deleted).

### Integration with CrossPlay's Shelf

Two clean integration options for upstream discussion:
- **Option A -- Built-in "SD Apps" entry inside `Apps`:** Zero changes to Home's row count (`Games` and `Apps` remain the only two folders, respecting `docs/shelf.md`'s two-folder discipline!). Tapping `SD APPS` opens the dynamic launcher listing `/apps/*/`.
- **Option B -- Dynamic rows appended inside `Apps`:** Keeps the two-tap rule ("uniformly two taps to anything" from `docs/shelf.md`) by merging `/apps/*/` entries directly at the end of the `Apps` folder list.

---

## 3. Path to Upstreaming Into `ma-r-s/crossplay` (Phase 3)

CrossPlay has a strong, explicitly documented engineering culture (`LOCAL_SCOPE.md`, `docs/shelf.md`, `docs/building-apps.md`, `docs/design-language.md`). To maximize the chances of an upstream PR being welcomed:

### Alignment Checklist for Upstream CrossPlay

- [ ] **Zero edits to CrossPoint-owned files:** Everything lives in `src/apps_local/sdapps/` (or similar) + minimal Shelf wiring, preserving CrossPlay's low-conflict upstream sync with CrossPoint.
- [ ] **Respects the two-folder Home rule:** Does not force a 3rd Home folder upstream (either lives as a launcher inside `Apps` or dynamically extends `Apps`).
- [ ] **Passes `stack_budget.py` & flash budget:** Runner compiles cleanly for all CrossPlay S3 boards (`x4pro`, `sticky`, `papermono`, `eego_a4`, `picco`) and keeps render-task stack usage well within budget.
- [ ] **Works on non-800×480 panels:** Uses `toybox::kPanelLong` / `kPanelShort` and renderer dimensions (compatible with EEGO A4's 552×768 panel).
- [ ] **Host tests & simulator coverage:** Pure manifest parser, path-jail validation, and Lua sandbox tests under `host-tests/sdapps/`, plus headless `sim-shot.sh` UI verification.
- [ ] **Strict sandboxing & privacy:** No arbitrary SD writes outside `/apps/<slug>/data/`, no unrequested background Wi-Fi, explicit permission gating for network access (matching `docs/sd-plugins.md`).
- [ ] **Clean documentation:** A concise `docs/sd-apps.md` documenting the manifest format, Host API v1, and 2 small example apps.

### Step-by-Step Roadmap

1. **Stage 1 -- Prototype in this fork (`src/apps_custom/sdapps/`):**
   - Vendor minimal Lua 5.4 (or `wasm3`) inside `src/apps_custom/sdapps/` with a PSRAM custom allocator.
   - Implement manifest discovery, sandboxed storage, display/input bindings, and watchdog/error screen.
   - Build 2–3 real personal apps on your Seeed Sticky as pure SD-card apps to validate the API ergonomics.
2. **Stage 2 -- Harden & test across targets:**
   - Add host unit tests (manifest parsing, path jail, instruction-limit abort, API bindings).
   - Verify builds & `stack_budget.py` across Sticky, X4 Pro, and the desktop simulator.
3. **Stage 3 -- Upstream proposal & PR to `ma-r-s/crossplay`:**
   - Open a concise GitHub Issue / Discussion on `ma-r-s/crossplay` showing the working prototype, flash/RAM numbers, API design, and screenshots on Sticky + simulator to align on folder UX (Option A vs. B) and API scope before opening the PR.
   - Address maintainer feedback and submit a clean PR against `ma-r-s/crossplay:xteink`.
4. **Stage 4 -- Graduate off the fork:**
   - Once merged and released by `ma-r-s/crossplay`, flash stock CrossPlay onto your Sticky -- your SD-card apps in `/apps/` continue working out of the box with zero fork maintenance.
