#include "WasmRuntime.h"

#include <algorithm>
#include <cstring>

#include "SdAppSandbox.h"
#include "wasm3/wasm3.h"

namespace sdapps {

namespace {

constexpr size_t kMaxHostString = 512;
constexpr size_t kMaxPathBuf = 256;

WasmRuntime* hostFrom(IM3ImportContext ctx) { return static_cast<WasmRuntime*>(ctx->userdata); }

// Safely copy a guest string into a NUL-terminated host buffer.
// Returns false if the guest range is out of bounds or negative.
bool copyGuestString(void* mem, uint32_t offset, int32_t len, char* out, size_t outCap) {
  if (out == nullptr || outCap == 0) return false;
  out[0] = '\0';
  if (len < 0) return false;
  if (len == 0) return true;
  const size_t memSize = m3_GetMemorySizeAt(mem);
  const size_t uoff = static_cast<size_t>(offset);
  const size_t ulen = static_cast<size_t>(len);
  if (uoff > memSize || ulen > memSize - uoff) return false;
  const size_t copyLen = std::min(ulen, outCap - 1);
  std::memcpy(out, static_cast<const uint8_t*>(mem) + uoff, copyLen);
  out[copyLen] = '\0';
  return true;
}

bool checkGuestRange(void* mem, uint32_t offset, int32_t len) {
  if (len < 0) return false;
  const size_t memSize = m3_GetMemorySizeAt(mem);
  const size_t uoff = static_cast<size_t>(offset);
  const size_t ulen = static_cast<size_t>(len);
  return uoff <= memSize && ulen <= memSize - uoff;
}

// ---- Display imports ---------------------------------------------------------------
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"

m3ApiRawFunction(host_display_width) {
  m3ApiReturnType(int32_t);
  auto* host = hostFrom(_ctx);
  m3ApiReturn(host->backend()->displayWidth());
}

m3ApiRawFunction(host_display_height) {
  m3ApiReturnType(int32_t);
  auto* host = hostFrom(_ctx);
  m3ApiReturn(host->backend()->displayHeight());
}

m3ApiRawFunction(host_display_set_orientation) {
  m3ApiGetArg(int32_t, orient);
  auto* host = hostFrom(_ctx);
  if (orient >= 0 && orient <= 3) {
    host->backend()->displaySetOrientation(static_cast<Orientation>(orient));
  }
  m3ApiSuccess();
}

m3ApiRawFunction(host_display_clear) {
  m3ApiGetArg(int32_t, color);
  hostFrom(_ctx)->backend()->displayClear(color != 0);
  m3ApiSuccess();
}

m3ApiRawFunction(host_display_pixel) {
  m3ApiGetArg(int32_t, x);
  m3ApiGetArg(int32_t, y);
  m3ApiGetArg(int32_t, color);
  hostFrom(_ctx)->backend()->displayPixel(x, y, color != 0);
  m3ApiSuccess();
}

m3ApiRawFunction(host_display_line) {
  m3ApiGetArg(int32_t, x0);
  m3ApiGetArg(int32_t, y0);
  m3ApiGetArg(int32_t, x1);
  m3ApiGetArg(int32_t, y1);
  m3ApiGetArg(int32_t, color);
  hostFrom(_ctx)->backend()->displayLine(x0, y0, x1, y1, color != 0);
  m3ApiSuccess();
}

m3ApiRawFunction(host_display_rect) {
  m3ApiGetArg(int32_t, x);
  m3ApiGetArg(int32_t, y);
  m3ApiGetArg(int32_t, w);
  m3ApiGetArg(int32_t, h);
  m3ApiGetArg(int32_t, color);
  hostFrom(_ctx)->backend()->displayRect(x, y, w, h, color != 0);
  m3ApiSuccess();
}

m3ApiRawFunction(host_display_fill_rect) {
  m3ApiGetArg(int32_t, x);
  m3ApiGetArg(int32_t, y);
  m3ApiGetArg(int32_t, w);
  m3ApiGetArg(int32_t, h);
  m3ApiGetArg(int32_t, color);
  hostFrom(_ctx)->backend()->displayFillRect(x, y, w, h, color != 0);
  m3ApiSuccess();
}

m3ApiRawFunction(host_display_circle) {
  m3ApiGetArg(int32_t, cx);
  m3ApiGetArg(int32_t, cy);
  m3ApiGetArg(int32_t, r);
  m3ApiGetArg(int32_t, color);
  hostFrom(_ctx)->backend()->displayCircle(cx, cy, r, color != 0);
  m3ApiSuccess();
}

m3ApiRawFunction(host_display_fill_circle) {
  m3ApiGetArg(int32_t, cx);
  m3ApiGetArg(int32_t, cy);
  m3ApiGetArg(int32_t, r);
  m3ApiGetArg(int32_t, color);
  hostFrom(_ctx)->backend()->displayFillCircle(cx, cy, r, color != 0);
  m3ApiSuccess();
}

m3ApiRawFunction(host_display_text) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(int32_t, x);
  m3ApiGetArg(int32_t, y);
  m3ApiGetArg(uint32_t, ptr);
  m3ApiGetArg(int32_t, len);
  m3ApiGetArg(int32_t, font);
  m3ApiGetArg(int32_t, color);

  char buf[kMaxHostString];
  if (!copyGuestString(_mem, ptr, len, buf, sizeof(buf))) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  const FontRole role = (font >= 0 && font <= 3) ? static_cast<FontRole>(font) : FontRole::Body;
  m3ApiReturn(hostFrom(_ctx)->backend()->displayText(x, y, buf, role, color != 0));
}

m3ApiRawFunction(host_display_measure_text) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(uint32_t, ptr);
  m3ApiGetArg(int32_t, len);
  m3ApiGetArg(int32_t, font);

  char buf[kMaxHostString];
  if (!copyGuestString(_mem, ptr, len, buf, sizeof(buf))) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  const FontRole role = (font >= 0 && font <= 3) ? static_cast<FontRole>(font) : FontRole::Body;
  m3ApiReturn(hostFrom(_ctx)->backend()->displayMeasureText(buf, role));
}

m3ApiRawFunction(host_display_header) {
  m3ApiGetArg(uint32_t, ptr);
  m3ApiGetArg(int32_t, len);
  char buf[128];
  if (!copyGuestString(_mem, ptr, len, buf, sizeof(buf))) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  hostFrom(_ctx)->backend()->displayHeader(buf);
  m3ApiSuccess();
}

m3ApiRawFunction(host_display_button_hints) {
  m3ApiGetArg(uint32_t, p1);
  m3ApiGetArg(int32_t, l1);
  m3ApiGetArg(uint32_t, p2);
  m3ApiGetArg(int32_t, l2);
  m3ApiGetArg(uint32_t, p3);
  m3ApiGetArg(int32_t, l3);
  m3ApiGetArg(uint32_t, p4);
  m3ApiGetArg(int32_t, l4);

  char b1[32], b2[32], b3[32], b4[32];
  if (!copyGuestString(_mem, p1, l1, b1, sizeof(b1)) || !copyGuestString(_mem, p2, l2, b2, sizeof(b2)) ||
      !copyGuestString(_mem, p3, l3, b3, sizeof(b3)) || !copyGuestString(_mem, p4, l4, b4, sizeof(b4))) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  hostFrom(_ctx)->backend()->displayButtonHints(b1, b2, b3, b4);
  m3ApiSuccess();
}

m3ApiRawFunction(host_display_flush) {
  m3ApiGetArg(int32_t, mode);
  const RefreshMode rm = (mode >= 0 && mode <= 2) ? static_cast<RefreshMode>(mode) : RefreshMode::Fast;
  hostFrom(_ctx)->backend()->displayFlush(rm);
  m3ApiSuccess();
}

// ---- Input imports -----------------------------------------------------------------

m3ApiRawFunction(host_input_button_released) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(int32_t, btn);
  if (btn < 0 || btn > 5) m3ApiReturn(0);
  m3ApiReturn(hostFrom(_ctx)->backend()->inputButtonReleased(static_cast<ButtonId>(btn)) ? 1 : 0);
}

m3ApiRawFunction(host_input_button_pressed) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(int32_t, btn);
  if (btn < 0 || btn > 5) m3ApiReturn(0);
  m3ApiReturn(hostFrom(_ctx)->backend()->inputButtonPressed(static_cast<ButtonId>(btn)) ? 1 : 0);
}

m3ApiRawFunction(host_input_button_held) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(int32_t, btn);
  if (btn < 0 || btn > 5) m3ApiReturn(0);
  m3ApiReturn(hostFrom(_ctx)->backend()->inputButtonHeld(static_cast<ButtonId>(btn)) ? 1 : 0);
}

m3ApiRawFunction(host_input_poll_touch) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(uint32_t, outPtr);
  if (!checkGuestRange(_mem, outPtr, static_cast<int32_t>(sizeof(TouchEvent)))) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  TouchEvent ev{};
  const bool has = hostFrom(_ctx)->backend()->inputPollTouch(ev);
  if (has) {
    std::memcpy(static_cast<uint8_t*>(_mem) + outPtr, &ev, sizeof(TouchEvent));
  }
  m3ApiReturn(has ? 1 : 0);
}

// ---- Jailed storage imports --------------------------------------------------------

m3ApiRawFunction(host_storage_read) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(uint32_t, pathPtr);
  m3ApiGetArg(int32_t, pathLen);
  m3ApiGetArg(uint32_t, outPtr);
  m3ApiGetArg(int32_t, outCap);

  auto* host = hostFrom(_ctx);
  if (!host->manifest().hasPermission(kPermStorage)) m3ApiReturn(kErrDenied);

  char rel[128];
  if (!copyGuestString(_mem, pathPtr, pathLen, rel, sizeof(rel)) || !checkGuestRange(_mem, outPtr, outCap)) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  char full[kMaxPathBuf];
  if (!resolveDataPath(host->appsRoot().c_str(), host->slug().c_str(), rel, full, sizeof(full))) {
    m3ApiReturn(kErrDenied);
  }
  m3ApiReturn(host->backend()->storageRead(full, static_cast<uint8_t*>(_mem) + outPtr, static_cast<size_t>(outCap)));
}

m3ApiRawFunction(host_storage_write) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(uint32_t, pathPtr);
  m3ApiGetArg(int32_t, pathLen);
  m3ApiGetArg(uint32_t, dataPtr);
  m3ApiGetArg(int32_t, dataLen);

  auto* host = hostFrom(_ctx);
  if (!host->manifest().hasPermission(kPermStorage)) m3ApiReturn(kErrDenied);

  char rel[128];
  if (!copyGuestString(_mem, pathPtr, pathLen, rel, sizeof(rel)) || !checkGuestRange(_mem, dataPtr, dataLen)) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  char full[kMaxPathBuf];
  if (!resolveDataPath(host->appsRoot().c_str(), host->slug().c_str(), rel, full, sizeof(full))) {
    m3ApiReturn(kErrDenied);
  }
  m3ApiReturn(
      host->backend()->storageWrite(full, static_cast<const uint8_t*>(_mem) + dataPtr, static_cast<size_t>(dataLen)));
}

m3ApiRawFunction(host_storage_exists) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(uint32_t, pathPtr);
  m3ApiGetArg(int32_t, pathLen);

  auto* host = hostFrom(_ctx);
  if (!host->manifest().hasPermission(kPermStorage)) m3ApiReturn(kErrDenied);

  char rel[128];
  if (!copyGuestString(_mem, pathPtr, pathLen, rel, sizeof(rel))) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  char full[kMaxPathBuf];
  if (!resolveDataPath(host->appsRoot().c_str(), host->slug().c_str(), rel, full, sizeof(full))) {
    m3ApiReturn(kErrDenied);
  }
  m3ApiReturn(host->backend()->storageExists(full) ? 1 : 0);
}

m3ApiRawFunction(host_storage_delete) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(uint32_t, pathPtr);
  m3ApiGetArg(int32_t, pathLen);

  auto* host = hostFrom(_ctx);
  if (!host->manifest().hasPermission(kPermStorage)) m3ApiReturn(kErrDenied);

  char rel[128];
  if (!copyGuestString(_mem, pathPtr, pathLen, rel, sizeof(rel))) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  char full[kMaxPathBuf];
  if (!resolveDataPath(host->appsRoot().c_str(), host->slug().c_str(), rel, full, sizeof(full))) {
    m3ApiReturn(kErrDenied);
  }
  m3ApiReturn(host->backend()->storageDelete(full) ? 1 : 0);
}

// ---- Hardware & Time imports -------------------------------------------------------

m3ApiRawFunction(host_time_millis) {
  m3ApiReturnType(int32_t);
  m3ApiReturn(static_cast<int32_t>(hostFrom(_ctx)->backend()->timeMillis()));
}

m3ApiRawFunction(host_time_epoch) {
  m3ApiReturnType(int64_t);
  m3ApiReturn(hostFrom(_ctx)->backend()->timeEpoch());
}

m3ApiRawFunction(host_device_battery_pct) {
  m3ApiReturnType(int32_t);
  m3ApiReturn(hostFrom(_ctx)->backend()->batteryPct());
}

m3ApiRawFunction(host_device_beep) {
  m3ApiGetArg(int32_t, freqHz);
  m3ApiGetArg(int32_t, durationMs);
  if (freqHz >= 0 && durationMs >= 0) {
    hostFrom(_ctx)->backend()->beep(static_cast<uint32_t>(freqHz), static_cast<uint32_t>(durationMs));
  }
  m3ApiSuccess();
}

m3ApiRawFunction(host_device_random_u32) {
  m3ApiReturnType(int32_t);
  m3ApiReturn(static_cast<int32_t>(hostFrom(_ctx)->backend()->randomU32()));
}

m3ApiRawFunction(host_device_board_name) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(uint32_t, outPtr);
  m3ApiGetArg(int32_t, outCap);
  if (!checkGuestRange(_mem, outPtr, outCap)) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  const char* name = hostFrom(_ctx)->backend()->boardName();
  if (name == nullptr) name = "";
  const size_t len = std::strlen(name);
  const size_t copyLen = outCap > 0 ? std::min(len, static_cast<size_t>(outCap)) : 0;
  if (copyLen > 0) {
    std::memcpy(static_cast<uint8_t*>(_mem) + outPtr, name, copyLen);
  }
  m3ApiReturn(static_cast<int32_t>(copyLen));
}

// ---- Network imports (permission-gated) --------------------------------------------

m3ApiRawFunction(host_net_http_get) {
  m3ApiReturnType(int32_t);
  m3ApiGetArg(uint32_t, urlPtr);
  m3ApiGetArg(int32_t, urlLen);
  m3ApiGetArg(uint32_t, outPtr);
  m3ApiGetArg(int32_t, outCap);
  m3ApiGetArg(uint32_t, statusPtr);

  auto* host = hostFrom(_ctx);
  if (!host->manifest().hasPermission(kPermNetwork)) m3ApiReturn(kErrDenied);

  char url[kMaxHostString];
  if (!copyGuestString(_mem, urlPtr, urlLen, url, sizeof(url)) || !checkGuestRange(_mem, outPtr, outCap) ||
      (statusPtr != 0 && !checkGuestRange(_mem, statusPtr, sizeof(int32_t)))) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }

  int32_t status = 0;
  const int32_t n =
      host->backend()->httpGet(url, static_cast<uint8_t*>(_mem) + outPtr, static_cast<size_t>(outCap), status);
  if (statusPtr != 0) {
    std::memcpy(static_cast<uint8_t*>(_mem) + statusPtr, &status, sizeof(int32_t));
  }
  m3ApiReturn(n);
}

// ---- Lifecycle & Logging imports ---------------------------------------------------

m3ApiRawFunction(host_app_request_update) {
  hostFrom(_ctx)->backend()->requestUpdate();
  m3ApiSuccess();
}

m3ApiRawFunction(host_app_leave) {
  hostFrom(_ctx)->backend()->leave();
  m3ApiSuccess();
}

m3ApiRawFunction(host_log) {
  m3ApiGetArg(int32_t, level);
  m3ApiGetArg(uint32_t, ptr);
  m3ApiGetArg(int32_t, len);
  char msg[256];
  if (!copyGuestString(_mem, ptr, len, msg, sizeof(msg))) {
    m3ApiTrap(m3Err_trapOutOfBoundsMemoryAccess);
  }
  hostFrom(_ctx)->backend()->log(level, msg);
  m3ApiSuccess();
}

#pragma GCC diagnostic pop

}  // namespace

WasmRuntime::~WasmRuntime() { unload(); }

void WasmRuntime::unload() {
  fnEnter_ = nullptr;
  fnLoop_ = nullptr;
  fnRender_ = nullptr;
  fnSleep_ = nullptr;
  fnExit_ = nullptr;
  module_ = nullptr;  // owned by runtime_ once loaded
  if (runtime_ != nullptr) {
    m3_FreeRuntime(runtime_);
    runtime_ = nullptr;
  }
  if (env_ != nullptr) {
    m3_FreeEnvironment(env_);
    env_ = nullptr;
  }
  wasmStorage_.clear();
  wasmStorage_.shrink_to_fit();
  backend_ = nullptr;
}

bool WasmRuntime::linkHostImports() {
  struct Binding {
    const char* name;
    const char* sig;
    M3RawCall fn;
  };
  static const Binding kBindings[] = {
      {"cp_display_width", "i()", host_display_width},
      {"cp_display_height", "i()", host_display_height},
      {"cp_display_set_orientation", "v(i)", host_display_set_orientation},
      {"cp_display_clear", "v(i)", host_display_clear},
      {"cp_display_pixel", "v(iii)", host_display_pixel},
      {"cp_display_line", "v(iiiii)", host_display_line},
      {"cp_display_rect", "v(iiiii)", host_display_rect},
      {"cp_display_fill_rect", "v(iiiii)", host_display_fill_rect},
      {"cp_display_circle", "v(iiii)", host_display_circle},
      {"cp_display_fill_circle", "v(iiii)", host_display_fill_circle},
      {"cp_display_text", "i(iiiiii)", host_display_text},
      {"cp_display_measure_text", "i(iii)", host_display_measure_text},
      {"cp_display_header", "v(ii)", host_display_header},
      {"cp_display_button_hints", "v(iiiiiiii)", host_display_button_hints},
      {"cp_display_flush", "v(i)", host_display_flush},
      {"cp_input_button_released", "i(i)", host_input_button_released},
      {"cp_input_button_pressed", "i(i)", host_input_button_pressed},
      {"cp_input_button_held", "i(i)", host_input_button_held},
      {"cp_input_poll_touch", "i(i)", host_input_poll_touch},
      {"cp_storage_read", "i(iiii)", host_storage_read},
      {"cp_storage_write", "i(iiii)", host_storage_write},
      {"cp_storage_exists", "i(ii)", host_storage_exists},
      {"cp_storage_delete", "i(ii)", host_storage_delete},
      {"cp_time_millis", "i()", host_time_millis},
      {"cp_time_epoch", "I()", host_time_epoch},
      {"cp_device_battery_pct", "i()", host_device_battery_pct},
      {"cp_device_beep", "v(ii)", host_device_beep},
      {"cp_device_random_u32", "i()", host_device_random_u32},
      {"cp_device_board_name", "i(ii)", host_device_board_name},
      {"cp_net_http_get", "i(iiiii)", host_net_http_get},
      {"cp_app_request_update", "v()", host_app_request_update},
      {"cp_app_leave", "v()", host_app_leave},
      {"cp_log", "v(iii)", host_log},
  };

  for (const auto& b : kBindings) {
    const M3Result res = m3_LinkRawFunctionEx(module_, "env", b.name, b.sig, b.fn, this);
    if (res != m3Err_none && res != m3Err_functionLookupFailed) {
      lastError_ = std::string("link failed for ") + b.name + ": " + res;
      return false;
    }
  }
  return true;
}

void WasmRuntime::armGasBudget() {
  if (runtime_ != nullptr && gasEnabled_ && callGasUnits_ > 0) {
    m3_SetResourceLimit(runtime_, c_m3Limit_GasUnits, callGasUnits_);
  }
}

void WasmRuntime::recordGasUsage() {
  if (runtime_ != nullptr && gasEnabled_) {
    lastCallGas_ = m3_GetResourceUsage(runtime_, c_m3Limit_GasUnits);
  } else {
    lastCallGas_ = 0;
  }
}

bool WasmRuntime::load(const uint8_t* wasmBytes, const size_t wasmLen, const Manifest& manifest,
                       const RuntimeConfig& config, HostBackend& backend) {
  unload();
  lastError_.clear();

  if (wasmBytes == nullptr || wasmLen < 8) {
    lastError_ = "empty or truncated wasm binary";
    return false;
  }

  manifest_ = manifest;
  appsRoot_ = config.appsRoot ? config.appsRoot : "/apps";
  slug_ = config.slug ? config.slug : "app";
  callGasUnits_ = config.callGasUnits;
  gasEnabled_ = config.enableGasMetering;
  backend_ = &backend;

  wasmStorage_.assign(wasmBytes, wasmBytes + wasmLen);

  env_ = m3_NewEnvironment();
  if (env_ == nullptr) {
    lastError_ = "failed to allocate wasm3 environment";
    unload();
    return false;
  }

  runtime_ = m3_NewRuntime(env_, config.stackBytes, this);
  if (runtime_ == nullptr) {
    lastError_ = "failed to allocate wasm3 runtime";
    unload();
    return false;
  }

  m3_SetValidation(runtime_, true);
  const uint64_t memLimitBytes = static_cast<uint64_t>(manifest_.memoryKb) * 1024ULL;
  if (const M3Result res = m3_SetResourceLimit(runtime_, c_m3Limit_MemoryBytes, memLimitBytes); res != m3Err_none) {
    lastError_ = std::string("memory limit error: ") + res;
    unload();
    return false;
  }

  // Arm gas before parsing/compiling so compiled functions emit gas checks.
  armGasBudget();

  IM3Module mod = nullptr;
  M3Result res = m3_ParseModule(env_, &mod, wasmStorage_.data(), static_cast<uint32_t>(wasmStorage_.size()));
  if (res != m3Err_none) {
    lastError_ = std::string("parse failed: ") + res;
    unload();
    return false;
  }

  res = m3_LoadModule(runtime_, mod);
  if (res != m3Err_none) {
    m3_FreeModule(mod);
    lastError_ = std::string("load failed: ") + res;
    unload();
    return false;
  }
  module_ = mod;

  if (!linkHostImports()) {
    unload();
    return false;
  }

  // Run WASI reactor initialization (_initialize) if the module exports it
  // (e.g. C++ global constructors).
  IM3Function fnInit = nullptr;
  if (m3_FindFunction(&fnInit, runtime_, "_initialize") == m3Err_none && fnInit != nullptr) {
    armGasBudget();
    res = m3_CallV(fnInit);
    recordGasUsage();
    if (res != m3Err_none) {
      lastError_ = std::string("_initialize failed: ") + res;
      unload();
      return false;
    }
  }

  // Resolve lifecycle exports. app_render is optional only for pure-compute
  // test modules; normal UI apps export app_render.
  m3_FindFunction(&fnEnter_, runtime_, "app_enter");
  m3_FindFunction(&fnLoop_, runtime_, "app_loop");
  m3_FindFunction(&fnRender_, runtime_, "app_render");
  m3_FindFunction(&fnSleep_, runtime_, "app_sleep");
  m3_FindFunction(&fnExit_, runtime_, "app_exit");

  return true;
}

bool WasmRuntime::invokeZeroArg(M3Function* fn, const char* label) {
  if (runtime_ == nullptr) {
    lastError_ = "runtime not loaded";
    return false;
  }
  if (fn == nullptr) return true;
  armGasBudget();
  const M3Result res = m3_CallV(fn);
  recordGasUsage();
  if (res != m3Err_none) {
    lastError_ = std::string(label) + " trapped: " + res;
    return false;
  }
  return true;
}

bool WasmRuntime::callEnter() { return invokeZeroArg(fnEnter_, "app_enter"); }
bool WasmRuntime::callLoop() { return invokeZeroArg(fnLoop_, "app_loop"); }
bool WasmRuntime::callRender() { return invokeZeroArg(fnRender_, "app_render"); }
bool WasmRuntime::callSleep() { return invokeZeroArg(fnSleep_, "app_sleep"); }
bool WasmRuntime::callExit() { return invokeZeroArg(fnExit_, "app_exit"); }

bool WasmRuntime::callExportVoid(const char* name) {
  if (runtime_ == nullptr) {
    lastError_ = "runtime not loaded";
    return false;
  }
  IM3Function fn = nullptr;
  M3Result res = m3_FindFunction(&fn, runtime_, name);
  if (res != m3Err_none || fn == nullptr) {
    lastError_ = std::string("missing export: ") + name;
    return false;
  }
  return invokeZeroArg(fn, name);
}

bool WasmRuntime::callExportI32(const char* name, int32_t& out) {
  if (runtime_ == nullptr) return false;
  IM3Function fn = nullptr;
  if (m3_FindFunction(&fn, runtime_, name) != m3Err_none || fn == nullptr) {
    lastError_ = std::string("missing export: ") + name;
    return false;
  }
  armGasBudget();
  const M3Result res = m3_CallV(fn);
  recordGasUsage();
  if (res != m3Err_none) {
    lastError_ = std::string(name) + " trapped: " + res;
    return false;
  }
  m3_GetResultsV(fn, &out);
  return true;
}

bool WasmRuntime::callExportI32(const char* name, int32_t a0, int32_t& out) {
  if (runtime_ == nullptr) return false;
  IM3Function fn = nullptr;
  if (m3_FindFunction(&fn, runtime_, name) != m3Err_none || fn == nullptr) {
    lastError_ = std::string("missing export: ") + name;
    return false;
  }
  armGasBudget();
  const M3Result res = m3_CallV(fn, a0);
  recordGasUsage();
  if (res != m3Err_none) {
    lastError_ = std::string(name) + " trapped: " + res;
    return false;
  }
  m3_GetResultsV(fn, &out);
  return true;
}

bool WasmRuntime::callExportI32(const char* name, int32_t a0, int32_t a1, int32_t& out) {
  if (runtime_ == nullptr) return false;
  IM3Function fn = nullptr;
  if (m3_FindFunction(&fn, runtime_, name) != m3Err_none || fn == nullptr) {
    lastError_ = std::string("missing export: ") + name;
    return false;
  }
  armGasBudget();
  const M3Result res = m3_CallV(fn, a0, a1);
  recordGasUsage();
  if (res != m3Err_none) {
    lastError_ = std::string(name) + " trapped: " + res;
    return false;
  }
  m3_GetResultsV(fn, &out);
  return true;
}

bool WasmRuntime::callExportI32(const char* name, int32_t a0, int32_t a1, int32_t a2, int32_t& out) {
  if (runtime_ == nullptr) return false;
  IM3Function fn = nullptr;
  if (m3_FindFunction(&fn, runtime_, name) != m3Err_none || fn == nullptr) {
    lastError_ = std::string("missing export: ") + name;
    return false;
  }
  armGasBudget();
  const M3Result res = m3_CallV(fn, a0, a1, a2);
  recordGasUsage();
  if (res != m3Err_none) {
    lastError_ = std::string(name) + " trapped: " + res;
    return false;
  }
  m3_GetResultsV(fn, &out);
  return true;
}

uint8_t* WasmRuntime::memory(size_t* outSize) const {
  if (module_ == nullptr) {
    if (outSize) *outSize = 0;
    return nullptr;
  }
  size_t sz = 0;
  uint8_t* ptr = m3_GetMemory(module_, &sz, 0);
  if (outSize) *outSize = sz;
  return ptr;
}

uint64_t WasmRuntime::memoryUsageBytes() const {
  if (runtime_ == nullptr) return 0;
  return m3_GetResourceUsage(runtime_, c_m3Limit_MemoryBytes);
}

}  // namespace sdapps
