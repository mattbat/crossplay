// Unit, sandbox, and runtime safety tests for CrossPlay's SD-card WebAssembly
// app loader (`src/apps_local/sdapps/`).

#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "MockHostBackend.h"
#include "SdAppManifest.h"
#include "SdAppSandbox.h"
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

bool readFileBytes(const char* path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  out.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  return !out.empty();
}

void testManifestParser() {
  sdapps::Manifest m;

  // Valid full manifest
  const char* validJson = R"({
    "title": "CONNECT FOUR",
    "api_version": 1,
    "entry": "game.wasm",
    "version": "1.2.3",
    "author": "matt",
    "orientation": "landscape",
    "memory_kb": 768,
    "permissions": ["storage", "network"],
    "extra_ignored": {"nested": [1, true, null, "ok"]}
  })";
  check(sdapps::parseManifest(validJson, std::strlen(validJson), m) == sdapps::ManifestError::Ok,
        "valid full manifest parses");
  check(std::strcmp(m.title, "CONNECT FOUR") == 0, "title parsed");
  check(std::strcmp(m.entry, "game.wasm") == 0, "entry parsed");
  check(std::strcmp(m.version, "1.2.3") == 0, "version parsed");
  check(std::strcmp(m.author, "matt") == 0, "author parsed");
  check(m.apiVersion == 1, "api_version == 1");
  check(m.memoryKb == 768, "memory_kb == 768");
  check(m.orientation == sdapps::Orientation::Landscape, "orientation landscape");
  check(m.hasPermission(sdapps::kPermStorage), "has storage perm");
  check(m.hasPermission(sdapps::kPermNetwork), "has network perm");

  // Minimal manifest uses safe defaults
  const char* minJson = R"({"title": "TINY", "api_version": 1})";
  sdapps::Manifest m2;
  check(sdapps::parseManifest(minJson, std::strlen(minJson), m2) == sdapps::ManifestError::Ok,
        "minimal manifest parses");
  check(std::strcmp(m2.entry, "app.wasm") == 0, "default entry app.wasm");
  check(m2.memoryKb == sdapps::kDefaultMemoryKb, "default memory_kb");
  check(m2.permissions == sdapps::kPermNone, "default permissions none");
  check(m2.orientation == sdapps::Orientation::Portrait, "default orientation portrait");

  // Memory clamping
  const char* lowMem = R"({"title": "A", "api_version": 1, "memory_kb": 1})";
  check(sdapps::parseManifest(lowMem, std::strlen(lowMem), m2) == sdapps::ManifestError::Ok, "low mem ok");
  check(m2.memoryKb == sdapps::kMinMemoryKb, "low mem clamped to min");

  const char* highMem = R"({"title": "A", "api_version": 1, "memory_kb": 99999})";
  check(sdapps::parseManifest(highMem, std::strlen(highMem), m2) == sdapps::ManifestError::Ok, "high mem ok");
  check(m2.memoryKb == sdapps::kMaxMemoryKb, "high mem clamped to max");

  // Rejection cases
  const char* noTitle = R"({"api_version": 1})";
  check(sdapps::parseManifest(noTitle, std::strlen(noTitle), m2) == sdapps::ManifestError::MissingTitle,
        "missing title rejected");

  const char* longTitle = R"({"title": "THIS TITLE IS WAY TOO LONG FOR SHELF", "api_version": 1})";
  check(sdapps::parseManifest(longTitle, std::strlen(longTitle), m2) == sdapps::ManifestError::TitleTooLong,
        "title > 24 chars rejected");

  const char* badApi = R"({"title": "A", "api_version": 2})";
  check(sdapps::parseManifest(badApi, std::strlen(badApi), m2) == sdapps::ManifestError::UnsupportedApiVersion,
        "unsupported api_version rejected");

  const char* badEntry1 = R"({"title": "A", "api_version": 1, "entry": "../evil.wasm"})";
  check(sdapps::parseManifest(badEntry1, std::strlen(badEntry1), m2) == sdapps::ManifestError::InvalidEntry,
        "traversal entry rejected");

  const char* badEntry2 = R"({"title": "A", "api_version": 1, "entry": "app.bin"})";
  check(sdapps::parseManifest(badEntry2, std::strlen(badEntry2), m2) == sdapps::ManifestError::InvalidEntry,
        "non-.wasm entry rejected");

  const char* badPerm = R"({"title": "A", "api_version": 1, "permissions": ["root"]})";
  check(sdapps::parseManifest(badPerm, std::strlen(badPerm), m2) == sdapps::ManifestError::UnknownPermission,
        "unknown permission rejected");

  const char* badOrient = R"({"title": "A", "api_version": 1, "orientation": "diagonal"})";
  check(sdapps::parseManifest(badOrient, std::strlen(badOrient), m2) == sdapps::ManifestError::InvalidOrientation,
        "invalid orientation rejected");

  const char* brokenJson = R"({"title": "A", "api_version": 1)";
  check(sdapps::parseManifest(brokenJson, std::strlen(brokenJson), m2) == sdapps::ManifestError::InvalidJson,
        "truncated json rejected");
}

void testSandboxPaths() {
  check(sdapps::isValidSlug("pomodoro"), "valid slug pomodoro");
  check(sdapps::isValidSlug("connect-four_2"), "valid slug with dash/underscore");
  check(!sdapps::isValidSlug(""), "empty slug rejected");
  check(!sdapps::isValidSlug(".."), "dotdot slug rejected");
  check(!sdapps::isValidSlug(".hidden"), "dot-prefixed slug rejected");
  check(!sdapps::isValidSlug("Upper"), "uppercase slug rejected");
  check(!sdapps::isValidSlug("a/b"), "slash in slug rejected");

  char out[128];
  check(sdapps::resolveDataPath("/apps", "pomodoro", "state.txt", out, sizeof(out)), "simple data path ok");
  check(std::strcmp(out, "/apps/pomodoro/data/state.txt") == 0, "resolved data path exact");

  check(sdapps::resolveDataPath("/apps/", "pomodoro", "sub/a.dat", out, sizeof(out)), "nested data path ok");
  check(std::strcmp(out, "/apps/pomodoro/data/sub/a.dat") == 0, "trailing root slash normalized");

  check(sdapps::resolveAppFilePath("/apps", "pomodoro", "app.wasm", out, sizeof(out)), "app file path ok");
  check(std::strcmp(out, "/apps/pomodoro/app.wasm") == 0, "resolved app file exact");

  // Traversal & injection attacks
  check(!sdapps::resolveDataPath("/apps", "pomodoro", "../other/x", out, sizeof(out)), "parent traversal blocked");
  check(!sdapps::resolveDataPath("/apps", "pomodoro", "a/../../x", out, sizeof(out)), "mid traversal blocked");
  check(!sdapps::resolveDataPath("/apps", "pomodoro", "/etc/passwd", out, sizeof(out)), "absolute path blocked");
  check(!sdapps::resolveDataPath("/apps", "pomodoro", "a\\b", out, sizeof(out)), "backslash blocked");
  check(!sdapps::resolveDataPath("/apps", "pomodoro", "C:file", out, sizeof(out)), "drive colon blocked");
  check(!sdapps::resolveDataPath("/apps", "pomodoro", "./a", out, sizeof(out)), "dot segment blocked");
  check(!sdapps::resolveDataPath("/apps", "pomodoro", "a//b", out, sizeof(out)), "double slash blocked");
  check(!sdapps::resolveDataPath("/apps", "pomodoro", "dir/", out, sizeof(out)), "trailing slash blocked");
  check(!sdapps::resolveDataPath("/apps", "pomodoro", "state.txt", out, 12), "buffer overflow rejected");
}

void testWasmSandbox(const char* probePath) {
  std::vector<uint8_t> wasm;
  check(readFileBytes(probePath, wasm), "loaded sandbox_probe.wasm");
  if (wasm.empty()) return;

  // 1. Corrupt binary rejected cleanly
  {
    sdapps::Manifest m;
    std::strcpy(m.title, "BAD");
    m.apiVersion = 1;
    sdapps::MockHostBackend backend;
    sdapps::WasmRuntime rt;
    const uint8_t garbage[] = {0x00, 0x61, 0x73, 0x6D, 0xFF, 0xFF, 0xFF, 0xFF};
    check(!rt.load(garbage, sizeof(garbage), m, sdapps::RuntimeConfig{}, backend), "corrupt wasm rejected");
    check(!rt.lastError().empty(), "corrupt wasm sets error message");
  }

  // 2. No permissions: storage & network denied, OOB trapped, infinite loop trapped by gas
  {
    sdapps::Manifest m;
    std::strcpy(m.title, "PROBE");
    m.apiVersion = 1;
    m.memoryKb = 256;
    m.permissions = sdapps::kPermNone;

    sdapps::RuntimeConfig cfg;
    cfg.appsRoot = "/apps";
    cfg.slug = "probe";
    cfg.callGasUnits = 500000ULL;  // low gas cap for fast runaway-loop test

    sdapps::MockHostBackend backend;
    sdapps::WasmRuntime rt;
    check(rt.load(wasm.data(), wasm.size(), m, cfg, backend), "probe module loaded");
    check(rt.callRender(), "probe app_render succeeds");
    check(backend.clearCount == 1 && backend.flushCount == 1, "render cleared and flushed");

    int32_t res = 0;
    check(rt.callExportI32("probe_storage_write", res) && res == sdapps::kErrDenied,
          "storage write denied without storage permission");
    check(backend.files.empty(), "no files written when denied");

    check(rt.callExportI32("probe_net_get", res) && res == sdapps::kErrDenied,
          "http_get denied without network permission");
    check(backend.httpCalls == 0, "no HTTP call made when denied");

    check(!rt.callExportI32("probe_oob_read", res), "OOB guest pointer trapped cleanly");
    check(rt.lastError().find("out of bounds") != std::string::npos || !rt.lastError().empty(),
          "OOB trap reported error");

    check(!rt.callExportI32("probe_infinite_loop", res), "infinite loop trapped by gas limit");
    check(rt.lastError().find("gas") != std::string::npos, "infinite loop reports out of gas");
  }

  // 3. With storage + network permissions: allowed calls work, traversal still blocked!
  {
    sdapps::Manifest m;
    std::strcpy(m.title, "PROBE");
    m.apiVersion = 1;
    m.memoryKb = 256;
    m.permissions = sdapps::kPermStorage | sdapps::kPermNetwork;

    sdapps::RuntimeConfig cfg;
    cfg.appsRoot = "/apps";
    cfg.slug = "probe";

    sdapps::MockHostBackend backend;
    backend.httpResponses["https://example.com/"] = "hello-net";

    sdapps::WasmRuntime rt;
    check(rt.load(wasm.data(), wasm.size(), m, cfg, backend), "probe loaded with permissions");

    int32_t res = 0;
    check(rt.callExportI32("probe_traversal_write", res) && res == sdapps::kErrDenied,
          "../escape.txt blocked even with storage permission");
    check(rt.callExportI32("probe_abs_write", res) && res == sdapps::kErrDenied,
          "/etc/passwd blocked even with storage permission");
    check(rt.callExportI32("probe_storage_write", res) && res == 5,
          "jailed ok.txt write succeeds with storage permission");
    check(backend.files.count("/apps/probe/data/ok.txt") == 1, "file landed strictly in /apps/probe/data/ok.txt");

    check(rt.callExportI32("probe_net_get", res) && res == 9, "http_get succeeds with network permission");
    check(backend.httpCalls == 1, "HTTP backend invoked once");
  }
}

}  // namespace

int main(int argc, char** argv) {
  const char* probePath = argc > 1 ? argv[1] : "host-tests/sdapps/fixtures/sandbox_probe.wasm";
  testManifestParser();
  testSandboxPaths();
  testWasmSandbox(probePath);
  std::printf("sdapps-unit: %d checks, %d failed\n", gChecks, gFailed);
  return gFailed == 0 ? 0 : 1;
}
