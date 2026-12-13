#pragma once

// Pure, freestanding manifest parser for SD-card WebAssembly apps.
// No Arduino, renderer, or SD card headers so host-tests/sdapps tests it
// directly.
//
// Each SD app lives under `/apps/<slug>/` with a `manifest.json`:
//   {
//     "title": "POMODORO",
//     "api_version": 1,
//     "entry": "app.wasm",
//     "version": "1.0.0",
//     "author": "matt",
//     "orientation": "portrait",
//     "memory_kb": 512,
//     "permissions": ["storage"]
//   }

#include <cstddef>
#include <cstdint>

namespace sdapps {

constexpr int kSupportedApiVersion = 1;
constexpr size_t kMaxTitleLen = 24;
constexpr size_t kMaxEntryLen = 48;
constexpr size_t kMaxVersionLen = 24;
constexpr size_t kMaxAuthorLen = 32;
constexpr size_t kMaxSlugLen = 32;

constexpr uint32_t kMinMemoryKb = 64;
constexpr uint32_t kDefaultMemoryKb = 512;
constexpr uint32_t kMaxMemoryKb = 2048;

enum Permission : uint32_t {
  kPermNone = 0,
  kPermStorage = 1u << 0,
  kPermNetwork = 1u << 1,
};

enum class Orientation : uint8_t {
  Portrait = 0,
  Landscape = 1,
  PortraitFlipped = 2,
  LandscapeFlipped = 3,
};

struct Manifest {
  char title[kMaxTitleLen + 1] = {};
  char entry[kMaxEntryLen + 1] = "app.wasm";
  char version[kMaxVersionLen + 1] = "0.1.0";
  char author[kMaxAuthorLen + 1] = {};
  int apiVersion = 0;
  uint32_t memoryKb = kDefaultMemoryKb;
  uint32_t permissions = kPermNone;
  Orientation orientation = Orientation::Portrait;

  bool hasPermission(Permission p) const { return (permissions & static_cast<uint32_t>(p)) != 0; }
};

enum class ManifestError : uint8_t {
  Ok = 0,
  InvalidJson,
  MissingTitle,
  TitleTooLong,
  InvalidTitleChars,
  UnsupportedApiVersion,
  InvalidEntry,
  UnknownPermission,
  InvalidOrientation,
};

const char* manifestErrorName(ManifestError err);

// Parse `json` (length `len`) into `out`. On failure `out` is left unchanged.
ManifestError parseManifest(const char* json, size_t len, Manifest& out);

}  // namespace sdapps
