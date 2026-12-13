# Custom Apps (Isolated from CrossPlay)

All of your personal apps live in `src/apps_custom/` so you can pull updates
from `ma-r-s/crossplay` with minimal or zero merge conflicts.

## How the isolation works

- **Your files:** Everything under `src/apps_custom/` and `scripts_custom/`.
  PlatformIO compiles everything under `src/` automatically, so `platformio.ini`
  does not need to be edited.
- **The only CrossPlay file touched:** `src/apps_local/Shelf.cpp` (2 lines:
  one `#include "../apps_custom/CustomShelf.h"` and one 3rd folder entry in
  `kFolders[]`).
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
3. Build and flash for your Seeed reTerminal Sticky:
   ```powershell
   pio run -e sticky -t upload
   # or release build:
   pio run -e gh_release_sticky -t upload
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
