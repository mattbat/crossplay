# SD-Card WebAssembly Apps (`SD APPS`)

CrossPlay can load standalone interactive apps directly from the SD card without
rebuilding or reflashing firmware. Authors write apps in C++20 (or any language
targeting `wasm32`) against a small, versioned C Host ABI (`api_version: 1`)
and copy `manifest.json` + `app.wasm` into `/apps/<slug>/` on the SD card.

## Design Goals

- **Zero CrossPoint-owned edits:** Everything lives under
  `src/apps_local/sdapps/` plus one `"SD APPS"` row in `src/apps_local/Shelf.cpp`,
  keeping CrossPlay's two-folder Home layout (`Games`, `Apps`) intact.
- **Zero idle RAM overhead:** Following CrossPlay's resource protocol, the
  `wasm3` environment, runtime, and linear memory are allocated in PSRAM inside
  `SdAppActivity::onEnter()` and freed completely in `onExit()`.
- **Crash & runaway-loop isolation:** Every module is validated before
  execution (`m3_SetValidation`), capped by `memory_kb` (`c_m3Limit_MemoryBytes`),
  and metered per call (`c_m3Limit_GasUnits`). Memory faults or infinite loops
  trap cleanly into an error screen that exits back to `SD APPS`.
- **Sandboxed storage & opt-in network:** Storage calls require `"storage"` in
  `manifest.json` and are jailed strictly to `/apps/<slug>/data/` (path
  traversal rejected). Network calls (`cp_net_http_get`) require `"network"`.
- **Portable across boards & simulator:** The same compiled `app.wasm` runs on
  Seeed Sticky, Xteink X4 Pro, M5Stack PaperMono, EEGO A4 (552×768), and the
  desktop simulator.

## SD-Card Package Layout

```text
/apps/<slug>/
  manifest.json    # metadata, api_version, permissions, orientation, memory_kb
  app.wasm         # compiled wasm32 reactor binary
  data/            # created on demand; app's sandboxed read/write directory
```

`<slug>` must be 1–32 characters of `[a-z0-9_-]` starting with `[a-z0-9]`.

### `manifest.json`

```json
{
  "title": "CONNECT FOUR",
  "api_version": 1,
  "entry": "app.wasm",
  "version": "1.0.0",
  "author": "you",
  "orientation": "portrait",
  "memory_kb": 512,
  "permissions": ["storage"]
}
```

| Field | Required | Rules |
|---|---|---|
| `title` | yes | 1–24 printable ASCII chars |
| `api_version` | yes | Must equal `1` |
| `entry` | no | Default `"app.wasm"`; single filename ending in `.wasm` |
| `version` | no | Up to 24 chars |
| `orientation` | no | `"portrait"` (default), `"landscape"`, `"portrait_flipped"`, `"landscape_flipped"` |
| `memory_kb` | no | Clamped to `[64, 2048]`, default `512` |
| `permissions` | no | Subset of `["storage", "network"]` |

## Host ABI v1 (`env.cp_*`)

Guest modules export standard lifecycle functions (`extern "C"`):
- `app_enter()` *(optional)* — called once on entry
- `app_loop()` *(optional)* — called each tick; poll input, update timers, call `cp_app_request_update()` or `cp_app_leave()`
- `app_render()` — draw the frame and call `cp_display_flush(mode)`
- `app_sleep()` *(optional)* — called before deep sleep
- `app_exit()` *(optional)* — called on exit before the runtime is destroyed

See [`sdk/crossplay_sdk.h`](../sdk/crossplay_sdk.h) for the C++20 wrapper and
[`src/apps_local/sdapps/SdAppHostApi.h`](../src/apps_local/sdapps/SdAppHostApi.h)
for the complete import table.

## Building an App

Using WASI SDK (`clang++ --target=wasm32-wasi`):

```bash
clang++ --target=wasm32-wasi -mexec-model=reactor -Os -fno-exceptions \
  -Isdk examples/sd-apps/pomodoro/main.cpp -o app.wasm \
  -Wl,--export=app_enter,--export=app_loop,--export=app_render,--export=app_sleep,--export=app_exit
```

See `examples/sd-apps/` for four full ports of built-in CrossPlay apps
(`pomodoro`, `connectfour`, `sign`, `weather`) and `host-tests/sdapps/` for the
automated unit, sandbox, behavioral parity, and performance benchmark suite.
