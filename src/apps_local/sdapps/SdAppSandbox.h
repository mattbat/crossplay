#pragma once

// Path sandboxing for SD-card WebAssembly apps. Freestanding so
// host-tests/sdapps can verify every traversal edge case directly.
//
// Every app is jailed to its own folder:
//   - Read/write data: `<appsRoot>/<slug>/data/<relPath>`
//   - Read-only assets: `<appsRoot>/<slug>/<relPath>`
//
// Rejects leading slashes, backslashes, `..` or `.` segments, control chars,
// colon/drive prefixes, and buffer overflow.

#include <cstddef>

namespace sdapps {

// Valid app directory slug: 1..32 chars of [a-z0-9_-], starting with [a-z0-9].
bool isValidSlug(const char* slug);

// Resolve a relative storage path inside `<appsRoot>/<slug>/data/`.
// Returns false and leaves `out` empty if any component is unsafe or overflows.
bool resolveDataPath(const char* appsRoot, const char* slug, const char* relPath, char* out, size_t outCap);

// Resolve a relative read-only asset path inside `<appsRoot>/<slug>/`.
bool resolveAppFilePath(const char* appsRoot, const char* slug, const char* relPath, char* out, size_t outCap);

}  // namespace sdapps
