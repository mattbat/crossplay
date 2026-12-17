#pragma once

// Freestanding WebAssembly runtime wrapper over vendored wasm3.
//
// Owns the M3Environment, M3Runtime, and loaded M3Module for one SD-card app.
// Enforces:
//   - Bytecode validation before execution (m3_SetValidation)
//   - Linear memory cap from manifest.memoryKb (c_m3Limit_MemoryBytes)
//   - Per-call execution gas budget (c_m3Limit_GasUnits) to trap runaway loops
//   - Strict manifest permission checks ("storage", "network")
//   - Path sandboxing via SdAppSandbox for every storage call
//
// Zero Arduino/ESP32 dependencies so host-tests/sdapps compiles and runs real
// .wasm binaries directly against MockHostBackend.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "SdAppHostApi.h"
#include "SdAppManifest.h"

struct M3Environment;
struct M3Runtime;
struct M3Module;
struct M3Function;

namespace sdapps {

constexpr uint32_t kDefaultStackBytes = 16 * 1024;
constexpr uint64_t kDefaultCallGasUnits =
    500000000000ULL;  // ~5e11 gas units (supports 7-ply AI while trapping infinite loops)

struct RuntimeConfig {
  const char* appsRoot = "/apps";
  const char* slug = "app";
  uint32_t stackBytes = kDefaultStackBytes;
  uint64_t callGasUnits = kDefaultCallGasUnits;
  bool enableGasMetering = true;
};

class WasmRuntime {
 public:
  WasmRuntime() = default;
  ~WasmRuntime();

  WasmRuntime(const WasmRuntime&) = delete;
  WasmRuntime& operator=(const WasmRuntime&) = delete;

  // Load, validate, and link a WebAssembly binary. Copies `wasmBytes` internally
  // (wasm3 references the module bytes for the lifetime of the module).
  // Returns false on error; inspect `lastError()`.
  bool load(const uint8_t* wasmBytes, size_t wasmLen, const Manifest& manifest, const RuntimeConfig& config,
            HostBackend& backend);

  void unload();
  bool isLoaded() const { return module_ != nullptr; }

  // Standard CrossPlay SD-app lifecycle exports.
  // Optional hooks (app_enter, app_loop, app_sleep, app_exit) are no-ops if absent.
  bool callEnter();
  bool callLoop();
  bool callRender();
  bool callSleep();
  bool callExit();

  // Generic helper for testing/benchmarking exported functions taking 0..3 i32s
  // and returning i32 (or void).
  bool callExportVoid(const char* name);
  bool callExportI32(const char* name, int32_t& out);
  bool callExportI32(const char* name, int32_t a0, int32_t& out);
  bool callExportI32(const char* name, int32_t a0, int32_t a1, int32_t& out);
  bool callExportI32(const char* name, int32_t a0, int32_t a1, int32_t a2, int32_t& out);

  // Direct linear memory access for host-side test harnesses.
  uint8_t* memory(size_t* outSize = nullptr) const;

  // Live resource telemetry.
  uint64_t memoryUsageBytes() const;
  uint64_t lastCallGasUnits() const { return lastCallGas_; }
  const std::string& lastError() const { return lastError_; }

  // Accessors used by bound host trampolines.
  HostBackend* backend() const { return backend_; }
  const Manifest& manifest() const { return manifest_; }
  const std::string& appsRoot() const { return appsRoot_; }
  const std::string& slug() const { return slug_; }

 private:
  bool linkHostImports();
  bool invokeZeroArg(M3Function* fn, const char* label);
  void armGasBudget();
  void recordGasUsage();

  M3Environment* env_ = nullptr;
  M3Runtime* runtime_ = nullptr;
  M3Module* module_ = nullptr;
  std::vector<uint8_t> wasmStorage_;

  M3Function* fnEnter_ = nullptr;
  M3Function* fnLoop_ = nullptr;
  M3Function* fnRender_ = nullptr;
  M3Function* fnSleep_ = nullptr;
  M3Function* fnExit_ = nullptr;

  HostBackend* backend_ = nullptr;
  Manifest manifest_;
  std::string appsRoot_;
  std::string slug_;
  uint64_t callGasUnits_ = kDefaultCallGasUnits;
  bool gasEnabled_ = true;
  uint64_t lastCallGas_ = 0;
  std::string lastError_;
};

}  // namespace sdapps
