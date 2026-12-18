# CrossPlay Extended -- Fork Architecture & Workflow Guide

**CrossPlay Extended** (`mattbat/crossplay-extended`) is a personal fork of
[CrossPlay](https://github.com/ma-r-s/crossplay) (which itself forks
[CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader))
for the **Seeed reTerminal Sticky**.

Its design goals are:

1. **Effortless upstream syncs** -- isolate all fork changes so new CrossPlay
   releases merge cleanly with minimal or zero conflicts.
2. **Native C/C++ custom apps** -- write full-speed, full-hardware-access apps
   directly under `src/apps_custom/` (appearing in the **My Apps** folder on
   Home).
3. **Fork-hosted Wi-Fi OTA updates** -- on-device **Settings -> Check for
   Updates** pulls Sticky releases from `mattbat/crossplay-extended` so upstream
   updates never overwrite your custom apps.
4. **Automated nightly upstream release PRs** -- a lightweight nightly job
   checks `ma-r-s/crossplay` for new releases; only when a new release drops
   does it merge, build `firmware-sticky.bin`, run tests, and open a PR for you
   to review and release when ready.
5. **Easy upstreaming to CrossPlay** -- export any custom app cleanly onto a
   pure `upstream/xteink` branch to propose it upstream via PR/MR.

---

## 1. Repository & Active Branches

| Item | Value |
|---|---|
| Upstream CrossPlay | `https://github.com/ma-r-s/crossplay` (`upstream` remote) |
| CrossPlay Extended (this fork) | `https://github.com/mattbat/crossplay-extended` (`origin` remote) |
| Local Checkout | `C:\Users\matth\repos\crossplay` |

### Branch Map

| Branch | Status | Purpose |
|---|---|---|
| **`custom`** | **Active (default)** | Your live CrossPlay Extended firmware: native C++ apps (`src/apps_custom/`), fork OTA, and custom CI/release workflows. All daily work happens here. |
| **`xteink`** | **Active (mirror)** | Clean mirror of `upstream/xteink` (`ma-r-s/crossplay`). Never commit custom code here; kept pure for clean diffs, merges, and upstream PRs. |
| `archive/wasm-sd-apps` | Archived | Preserved WebAssembly (`wasm3`) SD-card app loader prototype for posterity. Not active or merged into `custom`. |

---

## 2. Three-Layer Code Layout (Zero-Friction Merges)

```text
crossplay-extended/
|-- src/activities/, src/components/, lib/   <-- CrossPoint Reader (untouched)
|-- src/apps_local/                          <-- CrossPlay built-in Games & Apps (untouched except 3-line hook in Shelf.cpp)
|-- src/apps_custom/                         <-- YOUR native C++ apps (3rd Home folder: "My Apps")
|   |-- CustomShelf.h                        <-- Registry of your apps (add 1 line per app)
|   |-- hello/                               <-- Starter template app
|   `-- README.md                            <-- Quick developer guide
|-- scripts_custom/                          <-- Windows helper scripts
|   |-- sync-crossplay.{ps1,cmd}             <-- Manual preview/apply upstream sync
|   |-- wifi-flash.{ps1,cmd}                 <-- Wireless Developer Mode flasher
|   `-- export-upstream-pr.{ps1,cmd}         <-- Export a custom app onto a clean upstream PR branch
|-- docs_custom/
|   `-- PROJECT.md                           <-- This document
`-- .github/workflows/
    |-- custom-ci.yml                        <-- On-change CI (Sticky build, Simulator, Unit/Host tests, Format)
    |-- upstream-release-sync.yml            <-- Nightly check for new ma-r-s/crossplay releases -> auto-PR
    `-- custom-sticky-release.yml            <-- Tag-triggered Sticky OTA release publisher (vYYYY.MM.N)
```

### Complete list of upstream files touched on `custom`
Keeping this list tiny is what makes upstream merges conflict-free:

1. `src/apps_local/Shelf.cpp` (+3 lines: `#include "../apps_custom/CustomShelf.h"` and `"My Apps"` folder row).
2. `src/network/ReleaseSources.h` (points OTA checks at `mattbat/crossplay-extended/releases/latest`).
3. `host-tests/devreport/test_devreport.cpp` (matches the fork OTA URL).
4. `scripts_local/device-build-needed.sh` (+2 lines classifying `scripts_custom/*` and `docs_custom/*`).
5. `README.md` (fork notice banner at top).

---

## 3. GitHub Actions Workflows

Upstream's nightly 5-device audit (`crossplay-ci.yml`) and release workflows are
disabled on this fork. Only three lean workflows are active:

1. **`Custom CI`** (`.github/workflows/custom-ci.yml`)
   - Runs **only when you push to `custom` or open a PR against `custom`** (no
     idle nightly builds; skips pure Markdown/docs edits).
   - Runs 4 parallel jobs (~8-10 min total):
     - **Build Sticky Firmware** (`gh_release_sticky` + stack budget check +
       uploads `firmware-sticky.bin` artifact)
     - **Build Simulator** (`simulator_x4_pro`)
     - **Unit & Host Tests** (CMake GoogleTest + all `host-tests/*/run.sh`)
     - **Formatting** (`clang-format-21`)

2. **`Nightly Upstream Release Sync`** (`.github/workflows/upstream-release-sync.yml`)
   - Runs daily at `08:00 UTC` (2 AM CST / 3 AM CDT) or via manual dispatch.
   - **No new upstream release:** exits in ~13 seconds with zero builds.
   - **New `ma-r-s/crossplay` release detected:**
     - Mirrors the upstream tag, fast-forwards `xteink`, and merges the release
       into `sync/upstream-<tag>` branched from `custom`.
     - **Clean merge:** compiles `firmware-sticky.bin`, verifies the stack
       budget, runs unit & host tests, uploads `firmware-sticky-sync-<tag>` so
       you can flash and test before merging, and opens a PR against `custom`
       with upstream's release notes.
     - **Merge conflict:** aborts cleanly and opens a GitHub Issue listing the
       conflicting files and the local `.\scripts_custom\sync-crossplay.cmd`
       command.

3. **`Custom Sticky Release`** (`.github/workflows/custom-sticky-release.yml`)
   - Runs when you push a 3-part CalVer tag (`vYYYY.MM.N`, e.g. `v2026.12.2`) or
     dispatch manually with `publish_release=true`.
   - Stamps the version into `firmware-sticky.bin` and publishes a GitHub
     Release on `mattbat/crossplay-extended` for on-device Wi-Fi OTA.

---

## 4. Day-to-Day Developer Workflows

### Add a new native C++ app
1. Copy `src/apps_custom/hello/` to `src/apps_custom/<slug>/`.
2. Register one row in `src/apps_custom/CustomShelf.h`.
3. Test locally in the Windows desktop simulator (`.\run-sim.local.cmd --build`)
   or push to `custom` and let **Custom CI** verify everything.

### Release to your Seeed Sticky over Wi-Fi OTA
```powershell
git tag v2026.12.2
git push origin v2026.12.2
```
Once **Custom Sticky Release** completes (~8 min), tap **Settings -> Check for
Updates** on your Sticky.

### Propose one of your custom apps to CrossPlay upstream
```powershell
.\scripts_custom\export-upstream-pr.cmd -App <slug> -Shelf Apps -Title "MY APP"
```
This creates a spotless `upstream-pr/<slug>` branch straight off
`upstream/xteink` (zero fork commits), moves `src/apps_custom/<slug>/` to
`src/apps_local/<slug>/`, fixes relative includes, and prints the exact upstream
PR checklist (`Shelf.cpp`, `README.md`, `docs/buttons.md`, `site/index.html`,
`gh pr create --repo ma-r-s/crossplay`).
