#include "appstore.h"
#include "storage.h"
#include "net.h"
#include "settings.h"
#include "gfx.h"
#include <ArduinoJson.h>
#include <mbedtls/sha256.h>

namespace appstore {
static const char* APPS = "/apps";

static bool validId(const String& id) {
  if (id.length() < 1 || id.length() > 24) return false;
  for (char c : id) if (!(islower(c) || isdigit(c) || c == '_' || c == '-')) return false;
  return true;
}
static uint16_t parseColor(const String& s) {
  if (s.length() >= 7 && s[0] == '#') { uint32_t v = strtoul(s.c_str() + 1, nullptr, 16); return RGB((v >> 16) & 255, (v >> 8) & 255, v & 255); }
  return RGB(66, 165, 245);
}

bool parseHeader(const String& src, Manifest& m) {
  int pos = 0; bool any = false;
  while (pos < (int)src.length()) {
    int e = src.indexOf('\n', pos); if (e < 0) e = src.length();
    String ln = src.substring(pos, e); ln.trim(); pos = e + 1;
    if (!ln.length()) continue;
    if (!ln.startsWith("--@")) { if (ln.startsWith("--")) continue; break; }
    int sp = ln.indexOf(' '); if (sp < 0) continue;
    String k = ln.substring(3, sp), v = ln.substring(sp + 1); v.trim();
    if (k == "id") m.id = v; else if (k == "name") m.name = v; else if (k == "version") m.version = v; else if (k == "author") m.author = v;
    else if (k == "desc") m.desc = v; else if (k == "glyph") m.glyph = v; else if (k == "color") m.color = parseColor(v);
    any = true;
  }
  return any && m.id.length();
}

std::vector<Manifest> installed() {
  std::vector<Manifest> out; std::vector<storage::DirEntry> es;
  if (!storage::listDir(APPS, es)) return out;
  for (auto& e : es) {
    if (!e.isDir || !validId(e.name)) continue;
    String dir = String(APPS) + "/" + e.name, src;
    if (!storage::readFile(dir + "/main.lua", src, 700)) continue;
    Manifest m; m.dir = dir;
    parseHeader(src, m);
    m.id = e.name;                        // directory name is authoritative
    if (!m.name.length()) m.name = e.name;
    if (!m.glyph.length()) m.glyph = m.name.substring(0, 1);
    out.push_back(m);
  }
  return out;
}
bool isInstalled(const String& id, String* ver) {
  for (auto& m : installed()) if (m.id == id) { if (ver) *ver = m.version; return true; }
  return false;
}

int compareVersions(const String& a, const String& b) {
  int i = 0, j = 0;
  while (i < (int)a.length() || j < (int)b.length()) {
    long x = 0, y = 0;
    while (i < (int)a.length() && a[i] != '.') { if (isdigit(a[i])) x = x * 10 + (a[i] - '0'); i++; }
    while (j < (int)b.length() && b[j] != '.') { if (isdigit(b[j])) y = y * 10 + (b[j] - '0'); j++; }
    if (x != y) return x < y ? -1 : 1;
    i++; j++;
  }
  return 0;
}

bool uninstall(const String& id) {
  if (!validId(id)) return false;
  return storage::removeRecursive(String(APPS) + "/" + id);
}

static bool readLine(FsFile& f, String& out) {
  out = ""; int c;
  while ((c = f.read()) >= 0) { if (c == '\n') return true; if (c != '\r') out += (char)c; if (out.length() > 200) return false; }
  return out.length() > 0;
}
static bool safeRel(const String& p) {
  if (!p.length() || p.length() > 64 || p[0] == '/' || p.indexOf("..") >= 0 || p.indexOf('\\') >= 0) return false;
  for (char c : p) if (!(isalnum(c) || c == '_' || c == '-' || c == '.' || c == '/')) return false;
  return true;
}
static void clearKeepData(const String& dir) {
  std::vector<storage::DirEntry> es; if (!storage::listDir(dir, es)) return;
  for (auto& e : es) { if (e.name == "data") continue; String p = storage::join(dir, e.name); if (e.isDir) storage::removeRecursive(p); else storage::remove(p); }
}

bool installFile(const String& path, String& err) {
  if (!storage::ready()) { err = "SD card not mounted"; return false; }
  FsFile f = storage::open(path);
  if (!f) { err = "Cannot open file"; return false; }
  uint32_t size = f.fileSize();
  if (size > 3u * 1024 * 1024) { f.close(); err = "Package too large"; return false; }
  char magic[8] = {0}; f.read(magic, 8); f.seekSet(0);
  Manifest m;
  if (!memcmp(magic, "ESPAPP1\n", 8)) {
    // ---- bundle: first pass finds main.lua header, second pass extracts. Simple approach: extract to temp dir, then move.
    f.seekSet(8);
    String tmp = String(APPS) + "/.install"; storage::removeRecursive(tmp); storage::mkdirs(tmp);
    String line; bool haveMain = false; int files = 0; err = "";
    while (readLine(f, line)) {
      if (!line.startsWith("@file ")) { if (line.length()) { err = "Corrupt package"; break; } continue; }
      int sp = line.lastIndexOf(' '); String name = line.substring(6, sp); uint32_t len = line.substring(sp + 1).toInt();
      if (!safeRel(name) || len > 600 * 1024 || ++files > 64) { err = "Bad file entry"; break; }
      String full = tmp + "/" + name; int sl = full.lastIndexOf('/'); storage::mkdirs(full.substring(0, sl));
      FsFile o = storage::open(full, O_WRONLY | O_CREAT | O_TRUNC); if (!o) { err = "SD write error"; break; }
      static uint8_t buf[1024]; uint32_t left = len;
      while (left) { int n = f.read(buf, min<uint32_t>(left, sizeof buf)); if (n <= 0) break; if (o.write(buf, n) != (size_t)n) break; left -= n; }
      o.close(); if (left) { err = "Truncated package"; break; }
      if (name == "main.lua") haveMain = true;
      f.read();   // trailing newline
    }
    f.close();
    if (!err.length() && !haveMain) err = "Package has no main.lua";
    String src;
    if (!err.length() && (!storage::readFile(tmp + "/main.lua", src, 700) || !parseHeader(src, m))) err = "main.lua has no --@id header";
    if (!err.length() && !validId(m.id)) err = "Invalid app id";
    if (err.length()) { storage::removeRecursive(tmp); return false; }
    String dst = String(APPS) + "/" + m.id; storage::mkdirs(dst); clearKeepData(dst);
    std::vector<storage::DirEntry> es; storage::listDir(tmp, es);
    for (auto& e : es) storage::rename(storage::join(tmp, e.name), storage::join(dst, e.name));
    storage::removeRecursive(tmp);
    return true;
  }
  // ---- single-file Lua script
  String src; f.close();
  if (!storage::readFile(path, src, 3u * 1024 * 1024)) { err = "Read error"; return false; }
  if (!parseHeader(src, m)) { err = "Missing --@id header"; return false; }
  if (!validId(m.id)) { err = "Invalid app id (a-z 0-9 _ -)"; return false; }
  String dst = String(APPS) + "/" + m.id; storage::mkdirs(dst); clearKeepData(dst);
  if (!storage::writeFile(dst + "/main.lua", src)) { err = "SD write error"; return false; }
  return true;
}

bool fetchIndex(std::vector<StoreEntry>& out, String& err) {
  out.clear(); String b; int code;
  if (!net::httpGet(cfg.storeUrl, b, code, 65536, 12000)) { err = net::lastError(); return false; }
  JsonDocument d; if (deserializeJson(d, b)) { err = "Bad store index"; return false; }
  for (JsonObject o : d["apps"].as<JsonArray>()) {
    StoreEntry e; e.id = o["id"].as<String>(); e.name = o["name"] | e.id.c_str(); e.version = o["version"].as<String>(); e.author = o["author"].as<String>();
    e.desc = o["desc"].as<String>(); e.sha256 = o["sha256"].as<String>(); e.size = o["size"] | 0;
    e.url = net::resolveUrl(cfg.storeUrl, o["url"].as<String>());
    if (validId(e.id) && e.url.length()) out.push_back(e);
  }
  return true;
}

bool installFromStore(const StoreEntry& e, std::function<bool(size_t, size_t)> prog, String& err) {
  if (!storage::ready()) { err = "SD card not mounted"; return false; }
  storage::mkdirs("/install");
  String tmp = "/install/.download.app";
  FsFile f = storage::open(tmp, O_WRONLY | O_CREAT | O_TRUNC); if (!f) { err = "Cannot write to SD"; return false; }
  mbedtls_sha256_context sha; mbedtls_sha256_init(&sha); mbedtls_sha256_starts(&sha, 0);
  int code; size_t total; String e2;
  bool ok = net::httpDownload(e.url, [&](const uint8_t* b, size_t n) { mbedtls_sha256_update(&sha, b, n); return f.write(b, n) == n; }, prog, code, total, &e2);
  f.close();
  uint8_t h[32]; mbedtls_sha256_finish(&sha, h); mbedtls_sha256_free(&sha);
  if (!ok) { storage::remove(tmp); err = e2; return false; }
  if (e.sha256.length() == 64) {
    char t[65]; for (int i = 0; i < 32; i++) sprintf(t + 2 * i, "%02x", h[i]);
    if (!String(t).equalsIgnoreCase(e.sha256)) { storage::remove(tmp); err = "Checksum mismatch"; return false; }
  }
  bool r = installFile(tmp, err);
  storage::remove(tmp);
  return r;
}
}  // namespace appstore
