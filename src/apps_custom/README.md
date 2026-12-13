# Custom Apps (Isolated from CrossPlay)

All of your personal apps live in `src/apps_custom/` so you can pull updates
from `ma-r-s/crossplay` with minimal or zero merge conflicts.

## How the isolation works

- **Your files:** Everything under `src/apps_custom/`, `scripts_custom/`, and
  `.github/workflows/custom-sticky-release.yml`. PlatformIO compiles everything
  under `src/` automatically, so `platformio.ini` does not need to be edited.
- **The only CrossPlay files touched:**
  1. `src/apps_local/Shelf.cpp` (+3 lines: `#include "../apps_custom/CustomShelf.h"`
     and the 3rd Home folder row).
  2. `src/network/ReleaseSources.h` (redirects OTA "Check for Updates" to
     `mattbat/crossplay` so upstream updates don't overwrite your custom apps).
- **Home folder:** Appears on Home as **My Apps** (below Games and Apps), using
  the existing `UIIcon::Blocks` icon so no theme files need to be modified.

## Adding a new app

1. Copy `src/apps_custom/hello/` to `src/apps_custom/<yourapp>/` and rename the
   class/files.
2. Include your new header and add one row to `custom_shelf::kItems[]` in
   `src/apps_custom/CustomShelf.h`.
   - Titles must be 24 characters or fewer (`shelf::MAX_ITEM_TITLE`).
   - Reuse any 32px icon from `src/apps_local/ui/ToyboxIcons.h` or generate your
     own into `src/apps_custom/CustomIcons.h` via
     `freeink-sdk/libs/assets/Icons/tools/gen_icons.py`.
   - Always exit with `shelf::leave(renderer, mappedInput)` so Back returns to
     **My Apps**.

## Wireless updates (two options)

### Option 1: On-device Wi-Fi OTA ("Settings -> Check for Updates")

GitHub Actions builds `firmware-sticky.bin` for you in the cloud and publishes
it to your fork's GitHub Releases. Use 3-part CalVer tags (`vYYYY.MM.N`, e.g.
`v2026.12.1`) so they never collide with CrossPlay's `v1.x.y` tags:

```powershell
git tag v2026.12.1
git push origin v2026.12.1
```

Or trigger **Custom Sticky Release** manually from the GitHub Actions tab (set
`publish_release` = true and a `version` like `v2026.12.1`).

Once the release is published, tap **Settings -> Check for Updates** on your
Seeed Sticky to download and install it over Wi-Fi.

> **First-time bootstrap:** If your Sticky is still running stock CrossPlay,
> flash your first custom `firmware-sticky.bin` once (via Wi-Fi Developer Mode
> below or USB). After that, **Check for Updates** pulls straight from your fork.

### Option 2: Local Wi-Fi flashing via Developer Mode (no cable)

1. On your Sticky, enable **Settings -> System -> Developer Mode** and note its
   IP address and 6-digit pairing code.
2. Flash a downloaded `firmware-sticky.bin` (or build locally with `-Build`):

```powershell
# First time (pairs and flashes a downloaded firmware-sticky.bin):
.\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Pair 123456 -Firmware .\firmware-sticky.bin

# Subsequent flashes (reuses cached pairing code/token):
.\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Firmware .\firmware-sticky.bin

# Or build locally with PlatformIO and flash over Wi-Fi:
.\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Env sticky -Build

# Turn Developer Mode off when done:
.\scripts_custom\wifi-flash.cmd -Ip 192.168.1.42 -Disable
```

### USB flashing (optional)

```powershell
pio run -e sticky -t upload              # dev build (serial logs + serial bridge)
pio run -e gh_release_sticky -t upload   # release build
```

## Staying up to date with CrossPlay

Keep `xteink` as a clean mirror of `upstream/xteink` and do all of your work on
the `custom` branch.

Preview incoming CrossPlay updates:
```powershell
.\scripts_custom\sync-crossplay.cmd
```

Apply updates (fast-forwards `xteink`, merges into `custom`, updates submodules):
```powershell
.\scripts_custom\sync-crossplay.cmd -Apply
```

To inspect everything your fork owns compared to CrossPlay:
```powershell
git diff --stat xteink..custom
```
