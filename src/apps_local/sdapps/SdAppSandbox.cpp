#include "SdAppSandbox.h"

#include <cstdio>
#include <cstring>

#include "SdAppManifest.h"

namespace sdapps {

namespace {

bool isSafeRelPath(const char* relPath) {
  if (relPath == nullptr || relPath[0] == '\0') return false;
  if (relPath[0] == '/' || relPath[0] == '\\') return false;

  const char* p = relPath;
  while (*p != '\0') {
    const char* segStart = p;
    while (*p != '\0' && *p != '/') {
      const unsigned char c = static_cast<unsigned char>(*p);
      if (c < 0x20 || c > 0x7E) return false;
      if (c == '\\' || c == ':') return false;
      ++p;
    }
    const size_t segLen = static_cast<size_t>(p - segStart);
    if (segLen == 0) return false;  // rejects "//" or trailing "/"
    if (segLen == 1 && segStart[0] == '.') return false;
    if (segLen == 2 && segStart[0] == '.' && segStart[1] == '.') return false;
    if (*p == '/') {
      ++p;
      if (*p == '\0') return false;  // trailing slash
    }
  }
  return true;
}

bool joinPath(const char* base, const char* slug, const char* mid, const char* relPath, char* out,
              const size_t outCap) {
  if (out == nullptr || outCap == 0) return false;
  out[0] = '\0';
  if (base == nullptr || base[0] == '\0' || !isValidSlug(slug) || !isSafeRelPath(relPath)) return false;

  // Trim trailing slash on base if present (except lone "/").
  size_t baseLen = std::strlen(base);
  while (baseLen > 1 && base[baseLen - 1] == '/') --baseLen;

  int n = 0;
  if (mid != nullptr && mid[0] != '\0') {
    n = std::snprintf(out, outCap, "%.*s/%s/%s/%s", static_cast<int>(baseLen), base, slug, mid, relPath);
  } else {
    n = std::snprintf(out, outCap, "%.*s/%s/%s", static_cast<int>(baseLen), base, slug, relPath);
  }
  if (n < 0 || static_cast<size_t>(n) >= outCap) {
    out[0] = '\0';
    return false;
  }
  return true;
}

}  // namespace

bool isValidSlug(const char* slug) {
  if (slug == nullptr || slug[0] == '\0') return false;
  const size_t len = std::strlen(slug);
  if (len > kMaxSlugLen) return false;
  const char first = slug[0];
  const bool firstOk = (first >= 'a' && first <= 'z') || (first >= '0' && first <= '9');
  if (!firstOk) return false;
  for (size_t i = 0; i < len; ++i) {
    const char c = slug[i];
    const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    if (!ok) return false;
  }
  return true;
}

bool resolveDataPath(const char* appsRoot, const char* slug, const char* relPath, char* out, const size_t outCap) {
  return joinPath(appsRoot, slug, "data", relPath, out, outCap);
}

bool resolveAppFilePath(const char* appsRoot, const char* slug, const char* relPath, char* out, const size_t outCap) {
  return joinPath(appsRoot, slug, nullptr, relPath, out, outCap);
}

}  // namespace sdapps
