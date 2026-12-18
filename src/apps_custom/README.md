# CrossPlay Extended -- Native C++ Custom Apps

All of your personal apps live natively in C++ under `src/apps_custom/` so you
get full hardware speed and access while keeping upstream merges from
`ma-r-s/crossplay` effortless.

## How the isolation works

- **Your files:** Everything under `src/apps_custom/`, `scripts_custom/`,
  `docs_custom/`, and `.github/workflows/{custom-ci,custom-sticky-release,upstream-release-sync}.yml`.
  PlatformIO compiles everything under `src/` automatically, so `platformio.ini`
  does not need to be edited.
- **Minimal touchpoints in CrossPlay files:**
  1. `src/apps_local/Shelf.cpp` (+3 lines: `#include "../apps_custom/CustomShelf.h"`
     and the **My Apps** 3rd Home folder row).
  2. `src/network/ReleaseSources.h` (redirects OTA **Check for Updates** to
     `mattbat/crossplay-extended` so upstream updates do not overwrite your
     custom firmware).
  3. `host-tests/devreport/test_devreport.cpp` (asserts the fork OTA URL).
  4. `scripts_local/device-build-needed.sh` (classifies `scripts_custom/*` and
     `docs_custom/*` so CrossPlay's `gatepath` test passes).
- **Home folder:** Appears on Home as **My Apps** (below Games and Apps), using
  the existing `UIIcon::Blocks` icon so no theme files need to be modified.

## Adding a new native C++ app

1. Copy `src/apps_custom/hello/` to `src/apps_custom/<slug>/` and rename the
   class/files.
   - Keep pure logic in a freestanding `<Name>Core.{h,cpp}` (no Arduino/ESP32
     headers) and UI in `<Name>Activity.{h,cpp}` -- matching CrossPlay's own app
     pattern makes unit testing and upstreaming trivial.
   - Use relative includes into `src/apps_local/` (e.g. `#include "../../apps_local/Shelf.h"`).
2. Include your new header and add one row to `custom_shelf::kItems[]` in
   `src/apps_custom/CustomShelf.h`.
   - Titles must be 24 characters or fewer (`shelf::MAX_ITEM_TITLE`).
   - Reuse any 32px icon from `src/apps_local/ui/ToyboxIcons.h` or generate your
     own into `src/apps_custom/CustomIcons.h` via
     `freeink-sdk/libs/assets/Icons/tools/gen_icons.py`.
   - Always exit with `shelf::leave(renderer, mappedInput)` so Back returns to
     **My Apps**.
3. Push to `custom` -- **Custom CI** automatically builds Sticky firmware,
   builds the desktop simulator, runs unit/host tests, and checks formatting.

## Recommending a custom app to CrossPlay upstream (PR / MR)

Because your custom apps are standard native CrossPlay C++ activities, you can
propose any finished app to `ma-r-s/crossplay` on a spotless branch with zero
fork commits leaking in:

```powershell
.\scripts_custom\export-upstream-pr.cmd -App <slug> -Shelf Apps -Title "MY APP"
```

This creates `upstream-pr/<slug>` directly off `upstream/xteink`, copies
`src/apps_custom/<slug>/` into `src/apps_local/<slug>/`, rewrites relative
includes, and prints the exact checklist (`Shelf.cpp`, `README.md`,
`docs/buttons.md`, `site/index.html`, and `gh pr create --repo ma-r-s/crossplay`).

## Wireless OTA updates (Seeed Sticky)

### Option 1: On-device Wi-Fi OTA ("Settings -> Check for Updates")

GitHub Actions builds `firmware-sticky.bin` in the cloud and publishes it to
`mattbat/crossplay-extended` Releases. Use 3-part CalVer tags (`vYYYY.MM.N`,
e.g. `v2026.12.2`) so they never collide with upstream CrossPlay's `v1.x.y` tags:

```powershell
git tag v2026.12.2
git push origin v2026.12.2
```

Or trigger **Custom Sticky Release** manually from the GitHub Actions tab. Once
published, tap **Settings -> Check for Updates** on your Sticky.

### Option 2: Local Wi-Fi flashing via Developer Mode (no cable)

1. On your Sticky, enable **Settings -> System -> Developer Mode** and note its
   IP address and 6-digit pairing code.
2. Flash a downloaded `firmware-sticky.bin` (or build locally with `-Build`):

```powershell
.\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Pair 123456 -Firmware .\firmware-sticky.bin
.\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Firmware .\firmware-sticky.bin
.\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Disable
```

## Staying up to date with CrossPlay upstream

- **Automated (nightly):** **Nightly Upstream Release Sync** checks
  `ma-r-s/crossplay` daily (~13s when nothing changed). When a new upstream
  release drops, it merges it into `sync/upstream-<tag>`, builds
  `firmware-sticky.bin`, runs tests, and opens a PR against `custom` so you can
  review, test the preview binary, merge, and tag a release when ready.
- **Manual local sync:**
  ```powershell
  .\scripts_custom\sync-crossplay.cmd          # preview incoming commits
  .\scripts_custom\sync-crossplay.cmd -Apply   # fast-forward xteink and merge into custom
  ```
