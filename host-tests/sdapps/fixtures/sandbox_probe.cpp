// Security & sandbox probe module for host-tests/sdapps.
// Compiled to wasm32 to verify OOB memory traps, gas-budget infinite-loop
// traps, path traversal rejection, and manifest permission enforcement.

#include <cstdint>

#include "crossplay_sdk.h"

extern "C" {

CP_EXPORT("app_render") void app_render() {
  cp::display::clear(false);
  cp::display::flush(cp::Refresh::Fast);
}

CP_EXPORT("probe_infinite_loop") int32_t probe_infinite_loop() {
  volatile uint32_t x = 0;
  for (;;) {
    x += 1;
  }
  return static_cast<int32_t>(x);
}

CP_EXPORT("probe_oob_read") int32_t probe_oob_read() {
  // Pass an out-of-bounds guest pointer directly to cp_log.
  cp_log(1, reinterpret_cast<const char*>(0x7FFFFFF0u), 64);
  return 0;
}

CP_EXPORT("probe_traversal_write") int32_t probe_traversal_write() {
  const char payload[] = "pwned";
  return cp::storage::write("../escape.txt", payload, 5);
}

CP_EXPORT("probe_abs_write") int32_t probe_abs_write() {
  const char payload[] = "pwned";
  return cp::storage::write("/etc/passwd", payload, 5);
}

CP_EXPORT("probe_storage_write") int32_t probe_storage_write() {
  const char payload[] = "hello";
  return cp::storage::write("ok.txt", payload, 5);
}

CP_EXPORT("probe_net_get") int32_t probe_net_get() {
  char buf[64];
  int32_t status = 0;
  return cp::net::http_get("https://example.com/", buf, sizeof(buf), status);
}

}  // extern "C"
