#include "ota.h"
#include "net.h"
#include "settings.h"
#include "storage.h"
#include "config.h"
#include <Update.h>
#include <ArduinoJson.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>

namespace ota {
const char* runningPartition() { const esp_partition_t* p = esp_ota_get_running_partition(); return p ? p->label : "?"; }

String manifestUrl() {
  int s = cfg.storeUrl.lastIndexOf('/');
  return (s < 0 ? cfg.storeUrl : cfg.storeUrl.substring(0, s + 1)) + "firmware.json";
}

bool check(Info& o, String& err) {
  String b; int code;
  if (!net::httpGet(manifestUrl(), b, code, 4096, 10000)) { err = net::lastError(); return false; }
  JsonDocument d; if (deserializeJson(d, b)) { err = "Bad manifest"; return false; }
  o.version = d["version"].as<String>(); o.num = d["num"] | 0; o.sha256 = d["sha256"].as<String>(); o.size = d["size"] | 0;
  o.url = net::resolveUrl(manifestUrl(), d["url"].as<String>()); o.notes = d["notes"].as<String>(); o.ok = o.url.length() > 0;
  if (!o.ok) err = "Manifest has no url";
  return o.ok;
}

static String hex(const uint8_t* h) { char t[65]; for (int i = 0; i < 32; i++) sprintf(t + 2 * i, "%02x", h[i]); return t; }

bool fromUrl(const Info& i, Progress prog, String& err) {
  mbedtls_sha256_context sha; mbedtls_sha256_init(&sha); mbedtls_sha256_starts(&sha, 0);
  bool begun = false, firstChunk = true, bad = false;
  int code; size_t total = 0; String e2;
  bool ok = net::httpDownload(i.url, [&](const uint8_t* b, size_t n) {
    if (firstChunk) {
      firstChunk = false;
      if (b[0] != 0xE9) { bad = true; return false; }     // not an ESP image
      if (!Update.begin(i.size ? i.size : UPDATE_SIZE_UNKNOWN, U_FLASH)) { bad = true; return false; }
      begun = true;
    }
    mbedtls_sha256_update(&sha, b, n);
    return Update.write((uint8_t*)b, n) == n;
  }, prog, code, total, &e2);
  uint8_t h[32]; mbedtls_sha256_finish(&sha, h); mbedtls_sha256_free(&sha);
  if (!ok) { if (begun) Update.abort(); err = bad ? "Not a valid firmware image" : e2; return false; }
  if (i.sha256.length() == 64 && !hex(h).equalsIgnoreCase(i.sha256)) { Update.abort(); err = "Checksum mismatch"; return false; }
  if (!Update.end(true)) { err = Update.errorString(); return false; }
  return true;
}

bool fromFile(const String& path, Progress prog, String& err) {
  FsFile f = storage::open(path); if (!f) { err = "Cannot open file"; return false; }
  size_t sz = f.fileSize(); uint8_t first = 0; f.read(&first, 1); f.seekSet(0);
  if (sz < 100000 || first != 0xE9) { f.close(); err = "Not an app firmware (.bin)"; return false; }
  if (sz > 0x640000) { f.close(); err = "Image too large"; return false; }
  if (!Update.begin(sz, U_FLASH)) { f.close(); err = Update.errorString(); return false; }
  static uint8_t buf[2048]; size_t done = 0; int n;
  while ((n = f.read(buf, sizeof buf)) > 0) {
    if (Update.write(buf, n) != (size_t)n) { err = Update.errorString(); Update.abort(); f.close(); return false; }
    done += n; if (prog && !prog(done, sz)) { Update.abort(); f.close(); err = "Cancelled"; return false; }
  }
  f.close();
  if (!Update.end(true)) { err = Update.errorString(); return false; }
  return true;
}
}  // namespace ota
