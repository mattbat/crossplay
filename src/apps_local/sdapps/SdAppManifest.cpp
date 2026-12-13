#include "SdAppManifest.h"

#include <cctype>
#include <cstring>

namespace sdapps {

namespace {

struct Cursor {
  const char* p;
  const char* end;

  void skipWs() {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
  }

  bool consume(char c) {
    skipWs();
    if (p < end && *p == c) {
      ++p;
      return true;
    }
    return false;
  }

  // Parse a JSON string into `out` (up to `cap - 1` chars). Sets `truncated` if
  // the decoded value exceeded `cap - 1`.
  bool parseString(char* out, size_t cap, bool* truncated = nullptr) {
    if (truncated) *truncated = false;
    skipWs();
    if (p >= end || *p != '"') return false;
    ++p;
    size_t n = 0;
    while (p < end && *p != '"') {
      char c = *p++;
      if (static_cast<unsigned char>(c) < 0x20) return false;
      if (c == '\\') {
        if (p >= end) return false;
        char esc = *p++;
        switch (esc) {
          case '"':
          case '\\':
          case '/':
            c = esc;
            break;
          case 'b':
            c = '\b';
            break;
          case 'f':
            c = '\f';
            break;
          case 'n':
            c = '\n';
            break;
          case 'r':
            c = '\r';
            break;
          case 't':
            c = '\t';
            break;
          default:
            return false;
        }
      }
      if (out != nullptr && cap > 0) {
        if (n + 1 < cap) {
          out[n++] = c;
        } else if (truncated) {
          *truncated = true;
        }
      }
    }
    if (p >= end || *p != '"') return false;
    ++p;
    if (out != nullptr && cap > 0) out[n] = '\0';
    return true;
  }

  bool parseInt(int64_t& out) {
    skipWs();
    if (p >= end) return false;
    bool neg = false;
    if (*p == '-') {
      neg = true;
      ++p;
    }
    if (p >= end || !std::isdigit(static_cast<unsigned char>(*p))) return false;
    int64_t v = 0;
    while (p < end && std::isdigit(static_cast<unsigned char>(*p))) {
      v = v * 10 + (*p - '0');
      if (v > 1000000000LL) return false;
      ++p;
    }
    out = neg ? -v : v;
    return true;
  }

  bool skipValue(int depth = 0) {
    if (depth > 8) return false;
    skipWs();
    if (p >= end) return false;
    if (*p == '"') return parseString(nullptr, 0);
    if (*p == '{') {
      ++p;
      if (consume('}')) return true;
      for (;;) {
        if (!parseString(nullptr, 0)) return false;
        if (!consume(':')) return false;
        if (!skipValue(depth + 1)) return false;
        if (consume('}')) return true;
        if (!consume(',')) return false;
      }
    }
    if (*p == '[') {
      ++p;
      if (consume(']')) return true;
      for (;;) {
        if (!skipValue(depth + 1)) return false;
        if (consume(']')) return true;
        if (!consume(',')) return false;
      }
    }
    if (*p == '-' || std::isdigit(static_cast<unsigned char>(*p))) {
      while (p < end &&
             (std::isdigit(static_cast<unsigned char>(*p)) || *p == '-' || *p == '+' || *p == '.' || *p == 'e' ||
              *p == 'E')) {
        ++p;
      }
      return true;
    }
    if (end - p >= 4 && std::memcmp(p, "true", 4) == 0) {
      p += 4;
      return true;
    }
    if (end - p >= 5 && std::memcmp(p, "false", 5) == 0) {
      p += 5;
      return true;
    }
    if (end - p >= 4 && std::memcmp(p, "null", 4) == 0) {
      p += 4;
      return true;
    }
    return false;
  }
};

bool isSafeEntryFilename(const char* s) {
  if (s == nullptr || s[0] == '\0') return false;
  if (s[0] == '/' || s[0] == '\\' || s[0] == '.') return false;
  for (const char* q = s; *q != '\0'; ++q) {
    const unsigned char c = static_cast<unsigned char>(*q);
    if (c < 0x20 || c > 0x7E) return false;
    if (c == '/' || c == '\\' || c == ':') return false;
    if (c == '.' && q[1] == '.') return false;
  }
  const size_t len = std::strlen(s);
  return len > 5 && std::strcmp(s + len - 5, ".wasm") == 0;
}

bool isPrintableAscii(const char* s) {
  for (const char* q = s; *q != '\0'; ++q) {
    const unsigned char c = static_cast<unsigned char>(*q);
    if (c < 0x20 || c > 0x7E) return false;
  }
  return true;
}

}  // namespace

const char* manifestErrorName(const ManifestError err) {
  switch (err) {
    case ManifestError::Ok:
      return "ok";
    case ManifestError::InvalidJson:
      return "invalid_json";
    case ManifestError::MissingTitle:
      return "missing_title";
    case ManifestError::TitleTooLong:
      return "title_too_long";
    case ManifestError::InvalidTitleChars:
      return "invalid_title_chars";
    case ManifestError::UnsupportedApiVersion:
      return "unsupported_api_version";
    case ManifestError::InvalidEntry:
      return "invalid_entry";
    case ManifestError::UnknownPermission:
      return "unknown_permission";
    case ManifestError::InvalidOrientation:
      return "invalid_orientation";
  }
  return "unknown";
}

ManifestError parseManifest(const char* json, const size_t len, Manifest& out) {
  if (json == nullptr || len == 0) return ManifestError::InvalidJson;

  Cursor c{json, json + len};
  if (!c.consume('{')) return ManifestError::InvalidJson;

  Manifest parsed;
  bool sawTitle = false;
  bool sawApiVersion = false;

  if (!c.consume('}')) {
    for (;;) {
      char key[32] = {};
      bool keyTrunc = false;
      if (!c.parseString(key, sizeof(key), &keyTrunc)) return ManifestError::InvalidJson;
      if (!c.consume(':')) return ManifestError::InvalidJson;

      if (!keyTrunc && std::strcmp(key, "title") == 0) {
        bool trunc = false;
        if (!c.parseString(parsed.title, sizeof(parsed.title), &trunc)) return ManifestError::InvalidJson;
        if (trunc) return ManifestError::TitleTooLong;
        sawTitle = true;
      } else if (!keyTrunc && std::strcmp(key, "entry") == 0) {
        bool trunc = false;
        if (!c.parseString(parsed.entry, sizeof(parsed.entry), &trunc)) return ManifestError::InvalidJson;
        if (trunc || !isSafeEntryFilename(parsed.entry)) return ManifestError::InvalidEntry;
      } else if (!keyTrunc && std::strcmp(key, "version") == 0) {
        if (!c.parseString(parsed.version, sizeof(parsed.version))) return ManifestError::InvalidJson;
      } else if (!keyTrunc && std::strcmp(key, "author") == 0) {
        if (!c.parseString(parsed.author, sizeof(parsed.author))) return ManifestError::InvalidJson;
      } else if (!keyTrunc && std::strcmp(key, "api_version") == 0) {
        int64_t v = 0;
        if (!c.parseInt(v)) return ManifestError::InvalidJson;
        parsed.apiVersion = static_cast<int>(v);
        sawApiVersion = true;
      } else if (!keyTrunc && std::strcmp(key, "memory_kb") == 0) {
        int64_t v = 0;
        if (!c.parseInt(v)) return ManifestError::InvalidJson;
        if (v < static_cast<int64_t>(kMinMemoryKb)) v = kMinMemoryKb;
        if (v > static_cast<int64_t>(kMaxMemoryKb)) v = kMaxMemoryKb;
        parsed.memoryKb = static_cast<uint32_t>(v);
      } else if (!keyTrunc && std::strcmp(key, "orientation") == 0) {
        char orient[24] = {};
        if (!c.parseString(orient, sizeof(orient))) return ManifestError::InvalidJson;
        if (std::strcmp(orient, "portrait") == 0) {
          parsed.orientation = Orientation::Portrait;
        } else if (std::strcmp(orient, "landscape") == 0) {
          parsed.orientation = Orientation::Landscape;
        } else if (std::strcmp(orient, "portrait_flipped") == 0) {
          parsed.orientation = Orientation::PortraitFlipped;
        } else if (std::strcmp(orient, "landscape_flipped") == 0) {
          parsed.orientation = Orientation::LandscapeFlipped;
        } else {
          return ManifestError::InvalidOrientation;
        }
      } else if (!keyTrunc && std::strcmp(key, "permissions") == 0) {
        if (!c.consume('[')) return ManifestError::InvalidJson;
        if (!c.consume(']')) {
          for (;;) {
            char perm[24] = {};
            bool trunc = false;
            if (!c.parseString(perm, sizeof(perm), &trunc)) return ManifestError::InvalidJson;
            if (trunc) return ManifestError::UnknownPermission;
            if (std::strcmp(perm, "storage") == 0) {
              parsed.permissions |= kPermStorage;
            } else if (std::strcmp(perm, "network") == 0) {
              parsed.permissions |= kPermNetwork;
            } else {
              return ManifestError::UnknownPermission;
            }
            if (c.consume(']')) break;
            if (!c.consume(',')) return ManifestError::InvalidJson;
          }
        }
      } else {
        if (!c.skipValue()) return ManifestError::InvalidJson;
      }

      if (c.consume('}')) break;
      if (!c.consume(',')) return ManifestError::InvalidJson;
    }
  }

  c.skipWs();
  if (c.p != c.end) return ManifestError::InvalidJson;

  if (!sawTitle || parsed.title[0] == '\0') return ManifestError::MissingTitle;
  if (!isPrintableAscii(parsed.title)) return ManifestError::InvalidTitleChars;
  if (!sawApiVersion || parsed.apiVersion != kSupportedApiVersion) return ManifestError::UnsupportedApiVersion;
  if (!isSafeEntryFilename(parsed.entry)) return ManifestError::InvalidEntry;

  out = parsed;
  return ManifestError::Ok;
}

}  // namespace sdapps
