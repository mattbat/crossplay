// Behavioral parity & performance benchmark suite comparing native CrossPlay
// C++ apps/games against their standalone SD-card WebAssembly ports running
// inside CrossPlay's vendored wasm3 runtime.

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "ConnectFourBrain.h"
#include "ConnectFourCore.h"
#include "MockHostBackend.h"
#include "PomodoroCore.h"
#include "SdAppManifest.h"
#include "SignCore.h"
#include "WasmRuntime.h"

namespace {

int gChecks = 0;
int gFailed = 0;

void check(bool cond, const char* msg) {
  ++gChecks;
  if (!cond) {
    ++gFailed;
    std::fprintf(stderr, "FAIL: %s\n", msg);
  }
}

bool readFile(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  return !out.empty();
}

bool loadAppFromDir(const std::string& dir, const char* slug, sdapps::WasmRuntime& rt, sdapps::MockHostBackend& backend,
                    double& loadMs, size_t& wasmBytesOut, bool stripNetwork = false) {
  std::vector<uint8_t> mfBytes;
  if (!readFile(dir + "/manifest.json", mfBytes)) return false;
  sdapps::Manifest mf;
  if (sdapps::parseManifest(reinterpret_cast<const char*>(mfBytes.data()), mfBytes.size(), mf) !=
      sdapps::ManifestError::Ok) {
    return false;
  }
  if (stripNetwork) mf.permissions &= ~sdapps::kPermNetwork;

  std::vector<uint8_t> wasm;
  if (!readFile(dir + "/" + mf.entry, wasm)) return false;
  wasmBytesOut = wasm.size();

  sdapps::RuntimeConfig cfg;
  cfg.appsRoot = "/apps";
  cfg.slug = slug;

  const auto t0 = std::chrono::steady_clock::now();
  const bool ok = rt.load(wasm.data(), wasm.size(), mf, cfg, backend);
  const auto t1 = std::chrono::steady_clock::now();
  loadMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
  return ok;
}

double measureRenderUs(sdapps::WasmRuntime& rt, int iterations) {
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < iterations; ++i) {
    rt.callRender();
  }
  const auto t1 = std::chrono::steady_clock::now();
  return std::chrono::duration<double, std::micro>(t1 - t0).count() / iterations;
}

void testPomodoroParity(const std::string& examplesDir) {
  sdapps::MockHostBackend backend;
  sdapps::WasmRuntime rt;
  double loadMs = 0;
  size_t wasmBytes = 0;
  check(loadAppFromDir(examplesDir + "/pomodoro", "pomodoro", rt, backend, loadMs, wasmBytes),
        "pomodoro.wasm loads cleanly");
  if (!rt.isLoaded()) return;

  // 1. Pure core parity against native PomodoroCore.h
  const uint32_t stepCases[] = {0, 1, 4999, 5000, 5001, 12000, 59001, 1500000};
  for (uint32_t ms : stepCases) {
    int32_t wasmVal = -1;
    check(rt.callExportI32("cp_test_display_seconds", static_cast<int32_t>(ms), wasmVal),
          "pomodoro displaySeconds call");
    check(static_cast<uint32_t>(wasmVal) == pomodoro::displaySeconds(ms), "pomodoro displaySeconds matches native");
  }

  for (uint32_t left = 0; left <= 60; left += 5) {
    int32_t wasmVal = -1;
    check(rt.callExportI32("cp_test_ring_segments", static_cast<int32_t>(left), 60, 12, wasmVal),
          "pomodoro ringSegments call");
    check(static_cast<uint32_t>(wasmVal) == pomodoro::ringSegmentsLeft(left, 60, 12),
          "pomodoro ringSegmentsLeft matches native");
  }

  const uint32_t alarmCases[] = {0, 149, 150, 249, 250, 399, 400, 500, 799, 800, 1999, 2000, 59999, 60000};
  for (uint32_t ms : alarmCases) {
    int32_t wasmVal = -1;
    check(rt.callExportI32("cp_test_alarm_hz", static_cast<int32_t>(ms), wasmVal), "pomodoro alarmToneHz call");
    check(static_cast<uint32_t>(wasmVal) == pomodoro::alarmToneHz(ms), "pomodoro alarmToneHz matches native");
  }

  {
    int32_t wasmVal = -1;
    pomodoro::Entry nativeEntry;
    nativeEntry.select(pomodoro::Field::Minutes);
    nativeEntry.digit(4);
    nativeEntry.digit(5);
    check(rt.callExportI32("cp_test_entry_digits", 1, 4, 5, wasmVal), "pomodoro entry digits call");
    check(static_cast<uint32_t>(wasmVal) == nativeEntry.seconds(), "pomodoro Entry::seconds matches native (45m)");
  }

  // 2. End-to-end lifecycle: start -> tick -> finish -> alarm buzzer -> persist
  backend.nowMs = 10000;
  check(rt.callEnter(), "pomodoro app_enter");
  check(rt.callRender(), "pomodoro setup app_render");
  check(backend.lastHeader == "POMODORO", "pomodoro header drawn");

  // Press Confirm to start 25-min session
  backend.btnReleased[static_cast<int>(sdapps::ButtonId::Confirm)] = true;
  check(rt.callLoop(), "pomodoro start session");
  backend.clearInputs();

  int32_t mode = -1;
  check(rt.callExportI32("cp_test_mode", mode) && mode == 1, "pomodoro entered Running mode");
  const double renderUs = measureRenderUs(rt, 20);

  // Advance past 25 minutes -> Alarm + buzzer + persisted completed count
  backend.nowMs += 25U * 60U * 1000U + 100U;
  check(rt.callLoop(), "pomodoro reaches alarm");
  check(rt.callExportI32("cp_test_mode", mode) && mode == 2, "pomodoro entered Alarm mode");
  check(!backend.beepFreqs.empty() && backend.beepFreqs.back() == 1319, "pomodoro sounded 1319 Hz alarm tone");
  check(backend.files.count("/apps/pomodoro/data/state.txt") == 1, "pomodoro persisted state.txt to jailed data/");

  // Advance into 1568 Hz chime note
  backend.nowMs += 550U;
  check(rt.callLoop(), "pomodoro alarm advances to 1568 Hz");
  check(backend.beepFreqs.back() == 1568, "pomodoro transitioned to 1568 Hz tone");

  // Reload in a brand-new WasmRuntime and verify persistence survived!
  sdapps::WasmRuntime rt2;
  double loadMs2 = 0;
  size_t wasmBytes2 = 0;
  check(loadAppFromDir(examplesDir + "/pomodoro", "pomodoro", rt2, backend, loadMs2, wasmBytes2),
        "pomodoro reloads cleanly");
  check(rt2.callEnter(), "pomodoro reload app_enter");
  int32_t completed = 0;
  check(rt2.callExportI32("cp_test_completed", completed) && completed == 1,
        "pomodoro restored completed=1 from jailed SD storage");

  std::printf("[PERF] pomodoro:     wasm=%zu B (%.1f KiB) | load=%.2f ms | render=%.1f us | mem=%llu KiB\n",
              wasmBytes, wasmBytes / 1024.0, loadMs, renderUs,
              static_cast<unsigned long long>(rt.memoryUsageBytes() / 1024));
}

void testConnectFourParityAndPerf(const std::string& examplesDir) {
  sdapps::MockHostBackend backend;
  sdapps::WasmRuntime rt;
  double loadMs = 0;
  size_t wasmBytes = 0;
  check(loadAppFromDir(examplesDir + "/connectfour", "connectfour", rt, backend, loadMs, wasmBytes),
        "connectfour.wasm loads cleanly");
  if (!rt.isLoaded()) return;

  check(rt.callEnter(), "connectfour app_enter");

  // 1. Tactical parity: win-in-1 and block-in-1
  {
    connectfour::Game native;
    connectfour::start(native);
    check(rt.callExportVoid("cp_test_reset"), "wasm reset");

    // Sequence where Light builds 3-in-a-row on col 0..2 and Dark must block col 3
    const int seq[] = {0, 6, 1, 6, 2};
    for (int col : seq) {
      connectfour::drop(native, col);
      int32_t ok = 0;
      check(rt.callExportI32("cp_test_drop", col, ok) && ok == 1, "wasm drop matched native");
    }
    const int nativeCol = connectfour::chooseColumn(native);
    int32_t wasmCol = -1;
    const bool okCol = rt.callExportI32("cp_test_choose_col", wasmCol);
    if (!okCol) std::fprintf(stderr, "  connectfour choose_col error: %s\n", rt.lastError().c_str());
    check(okCol, "wasm chooseColumn succeeded");
    check(wasmCol == nativeCol && wasmCol == 3, "connectfour block-in-1 exact parity (col 3)");
  }

  // 2. Full deterministic AI-vs-AI game parity + CPU performance benchmark!
  //    Every single 7-ply alpha-beta search move must be 100% identical!
  connectfour::Game native;
  connectfour::start(native);
  check(rt.callExportVoid("cp_test_reset"), "wasm reset for full game");

  // Seed a balanced mid-game opening (non-terminal) so we benchmark multiple 7-ply moves
  const int opening[] = {3, 2, 3, 4, 2, 5};
  for (int col : opening) {
    connectfour::drop(native, col);
    int32_t ok = 0;
    rt.callExportI32("cp_test_drop", col, ok);
  }

  double nativeAiTotalMs = 0.0;
  double wasmAiTotalMs = 0.0;
  uint64_t totalGas = 0;
  int aiMoves = 0;
  constexpr int kBenchMoves = 4;

  while (!connectfour::over(native) && aiMoves < kBenchMoves) {
    const auto tn0 = std::chrono::steady_clock::now();
    const int nCol = connectfour::chooseColumn(native);
    const auto tn1 = std::chrono::steady_clock::now();
    nativeAiTotalMs += std::chrono::duration<double, std::milli>(tn1 - tn0).count();

    int32_t wCol = -1;
    const auto tw0 = std::chrono::steady_clock::now();
    const bool ok = rt.callExportI32("cp_test_choose_col", wCol);
    const auto tw1 = std::chrono::steady_clock::now();
    wasmAiTotalMs += std::chrono::duration<double, std::milli>(tw1 - tw0).count();
    totalGas += rt.lastCallGasUnits();

    check(ok && wCol == nCol, "connectfour 7-ply AI move matches native exactly");
    if (!ok || wCol != nCol) {
      std::fprintf(stderr, "  move %d mismatch: native=%d wasm=%d err=%s\n", aiMoves, nCol, wCol,
                   rt.lastError().c_str());
      break;
    }

    int32_t nEval = connectfour::evaluate(native, native.turn);
    int32_t wEval = 0;
    rt.callExportI32("cp_test_evaluate", static_cast<int32_t>(native.turn), wEval);
    check(wEval == nEval, "connectfour static evaluate() matches native");

    connectfour::drop(native, nCol);
    int32_t dropOk = 0;
    rt.callExportI32("cp_test_drop", wCol, dropOk);
    check(dropOk == 1, "wasm dropped chosen move");

    int32_t wOutcome = -1;
    int32_t wDiscs = -1;
    rt.callExportI32("cp_test_outcome", wOutcome);
    rt.callExportI32("cp_test_disc_count", wDiscs);
    check(wOutcome == static_cast<int32_t>(native.outcome), "connectfour outcome matches native");
    check(wDiscs == connectfour::discCount(native), "connectfour discCount matches native");
    ++aiMoves;
  }

  // Interactive touch move + render benchmark
  backend.resetFrameTelemetry();
  const double renderUs = measureRenderUs(rt, 20);
  check(backend.flushCount == 20 && backend.drawOps > 20 * 40, "connectfour draws full 7x6 board");

  // Back exits cleanly & saves stats
  backend.btnReleased[static_cast<int>(sdapps::ButtonId::Back)] = true;
  check(rt.callLoop(), "connectfour Back loop");
  check(backend.leaveCount == 1, "connectfour calls cp_app_leave on Back");
  check(backend.files.count("/apps/connectfour/data/stats.txt") == 1, "connectfour persisted stats.txt");

  const double ratio = nativeAiTotalMs > 0.0001 ? (wasmAiTotalMs / nativeAiTotalMs) : 0.0;
  std::printf("[PERF] connectfour:  wasm=%zu B (%.1f KiB) | load=%.2f ms | render=%.1f us | mem=%llu KiB\n",
              wasmBytes, wasmBytes / 1024.0, loadMs, renderUs,
              static_cast<unsigned long long>(rt.memoryUsageBytes() / 1024));
  if (aiMoves > 0) {
    std::printf("[PERF] connectfour 7-ply AI (%d moves): native=%.2f ms (%.2f ms/move) | wasm3=%.2f ms (%.2f ms/move) | "
                "ratio=%.1fx | avg_gas=%llu\n",
                aiMoves, nativeAiTotalMs, nativeAiTotalMs / aiMoves, wasmAiTotalMs, wasmAiTotalMs / aiMoves, ratio,
                static_cast<unsigned long long>(totalGas / static_cast<uint64_t>(aiMoves)));
  }
}

void testSignParity(const std::string& examplesDir) {
  sdapps::MockHostBackend backend;
  sdapps::WasmRuntime rt;
  double loadMs = 0;
  size_t wasmBytes = 0;
  check(loadAppFromDir(examplesDir + "/sign", "sign", rt, backend, loadMs, wasmBytes), "sign.wasm loads cleanly");
  if (!rt.isLoaded()) return;

  // 1. Pure SignCore parity
  for (int t = 0; t < 4; ++t) {
    int32_t w = -1;
    check(rt.callExportI32("cp_test_next_turn", t, w) && w == sign::nextTurn(t), "sign nextTurn matches native");
  }
  {
    int32_t w = -1;
    check(rt.callExportI32("cp_test_default_back_at", 0, 14, 10, w) && w == sign::defaultBackAt(false, 14, 10),
          "sign defaultBackAt(unknown) matches native");
    check(rt.callExportI32("cp_test_default_back_at", 1, 14, 10, w) && w == sign::defaultBackAt(true, 14, 10),
          "sign defaultBackAt(14:10) matches native");
    check(rt.callExportI32("cp_test_default_back_at", 1, 23, 50, w) && w == sign::defaultBackAt(true, 23, 50),
          "sign defaultBackAt(23:50 wrap) matches native");
    check(rt.callExportI32("cp_test_roundtrip_state", sign::TURN_LANDSCAPE, 1, w) && w == 1,
          "sign normalise + rememberCustom + encode/decode roundtrip matches native");
  }

  // 2. Interactive 4-way orientation switching + dark full-screen render + persistence
  check(rt.callEnter(), "sign app_enter");
  check(rt.callRender(), "sign menu render");

  // Confirm shows preset 0 ("BUSY", dark=true)
  backend.btnReleased[static_cast<int>(sdapps::ButtonId::Confirm)] = true;
  check(rt.callLoop(), "sign show preset");
  backend.clearInputs();

  int32_t showing = 0;
  check(rt.callExportI32("cp_test_showing", showing) && showing == 1, "sign entered full-screen display");
  check(rt.callRender(), "sign dark full-screen render");
  check(backend.lastClearBlack && backend.lastFlushMode == sdapps::RefreshMode::Full,
        "sign dark preset uses black clear + full refresh");

  // Rotate through Landscape -> PortraitFlipped -> LandscapeFlipped
  for (int expectedTurn = 1; expectedTurn <= 3; ++expectedTurn) {
    backend.btnReleased[static_cast<int>(sdapps::ButtonId::Confirm)] = true;
    check(rt.callLoop(), "sign rotate");
    backend.clearInputs();
    check(static_cast<int>(backend.orientation) == expectedTurn, "sign updated host orientation");
  }
  const double renderUs = measureRenderUs(rt, 20);
  check(backend.files.count("/apps/sign/data/sign.txt") == 1, "sign persisted sign.txt to jailed data/");

  std::printf("[PERF] sign:         wasm=%zu B (%.1f KiB) | load=%.2f ms | render=%.1f us | mem=%llu KiB\n",
              wasmBytes, wasmBytes / 1024.0, loadMs, renderUs,
              static_cast<unsigned long long>(rt.memoryUsageBytes() / 1024));
}

void testWeatherNetworkAndPerms(const std::string& examplesDir) {
  const std::string mockOpenMeteo = R"({
    "current": {"temperature_2m": 21.4, "weather_code": 63},
    "daily": {"temperature_2m_max": [24.0], "temperature_2m_min": [15.5]}
  })";

  // 1. With network permission -> fetches, parses, caches, renders, toggles C/F
  {
    sdapps::MockHostBackend backend;
    backend.httpResponses["*"] = mockOpenMeteo;

    sdapps::WasmRuntime rt;
    double loadMs = 0;
    size_t wasmBytes = 0;
    check(loadAppFromDir(examplesDir + "/weather", "weather", rt, backend, loadMs, wasmBytes),
          "weather.wasm loads cleanly");
    if (!rt.isLoaded()) return;

    check(rt.callEnter(), "weather app_enter fetches forecast");
    check(backend.httpCalls == 1, "weather called cp_net_http_get once");

    int32_t valid = 0, tenthsC = 0, wmo = 0, degF = 0;
    check(rt.callExportI32("cp_test_valid", valid) && valid == 1, "weather parsed Open-Meteo JSON");
    check(rt.callExportI32("cp_test_now_tenths_c", tenthsC) && tenthsC == 214, "weather parsed 21.4 C accurately");
    check(rt.callExportI32("cp_test_wmo_code", wmo) && wmo == 63, "weather parsed WMO code 63");
    check(rt.callExportI32("cp_test_to_deg", 214, 1, degF) && degF == 71, "weather 21.4C -> 71F");
    check(backend.files.count("/apps/weather/data/cache.txt") == 1, "weather persisted cache.txt");

    const double renderUs = measureRenderUs(rt, 20);
    bool foundRain = false;
    bool foundBoard = false;
    for (const auto& s : backend.drawnTexts) {
      if (s == "RAIN") foundRain = true;
      if (s.find("sticky") != std::string::npos) foundBoard = true;
    }
    check(foundRain, "weather rendered RAIN sky label");
    check(foundBoard, "weather rendered board name from cp_device_board_name");

    // Offline reload uses cached forecast from SD!
    backend.failHttp = true;
    sdapps::WasmRuntime rtOffline;
    double loadMs2 = 0;
    size_t wasmBytes2 = 0;
    check(loadAppFromDir(examplesDir + "/weather", "weather", rtOffline, backend, loadMs2, wasmBytes2),
          "weather offline reload ok");
    check(rtOffline.callEnter(), "weather offline app_enter");
    check(rtOffline.callExportI32("cp_test_valid", valid) && valid == 1, "weather loaded cached forecast offline");

    std::printf("[PERF] weather:      wasm=%zu B (%.1f KiB) | load=%.2f ms | render=%.1f us | mem=%llu KiB\n",
                wasmBytes, wasmBytes / 1024.0, loadMs, renderUs,
                static_cast<unsigned long long>(rt.memoryUsageBytes() / 1024));
  }

  // 2. Without network permission -> http_get cleanly returns kErrDenied
  {
    sdapps::MockHostBackend backend;
    backend.httpResponses["*"] = mockOpenMeteo;

    sdapps::WasmRuntime rt;
    double loadMs = 0;
    size_t wasmBytes = 0;
    check(loadAppFromDir(examplesDir + "/weather", "weather", rt, backend, loadMs, wasmBytes, true),
          "weather loaded without network permission");
    check(rt.callEnter(), "weather app_enter without network permission");
    int32_t err = 0;
    check(rt.callExportI32("cp_test_last_error", err) && err == sdapps::kErrDenied,
          "weather received CP_ERR_DENIED when network permission stripped");
    check(backend.httpCalls == 0, "host network backend never called when permission stripped");
  }
}

}  // namespace

int main(int argc, char** argv) {
  const std::string examplesDir = argc > 1 ? argv[1] : "examples/sd-apps";
  testPomodoroParity(examplesDir);
  testConnectFourParityAndPerf(examplesDir);
  testSignParity(examplesDir);
  testWeatherNetworkAndPerms(examplesDir);
  std::printf("sdapps-parity: %d checks, %d failed\n", gChecks, gFailed);
  return gFailed == 0 ? 0 : 1;
}
