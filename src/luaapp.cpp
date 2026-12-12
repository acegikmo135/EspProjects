// Lua 5.4 runtime for installable apps (.app packages).  Sandboxed: no io/os/package/debug libraries,
// file access limited to <app>/data/, per-callback time budget, 2 MB memory cap.
#include "apps.h"
#include "led.h"
#include "storage.h"
#include "net.h"
#include "appstore.h"
#include <time.h>
#include <esp_heap_caps.h>
extern "C" {
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

namespace {
using gfx::fb;
constexpr size_t MEM_LIMIT = 2 * 1024 * 1024;

class LuaScreen;
LuaScreen* cur = nullptr;

struct Mem { size_t used = 0; };
void* lalloc(void* ud, void* ptr, size_t osize, size_t nsize) {
  Mem* m = (Mem*)ud;
  if (nsize == 0) { if (ptr) { m->used -= osize; heap_caps_free(ptr); } return nullptr; }
  size_t old = ptr ? osize : 0;
  if (m->used - old + nsize > MEM_LIMIT) return nullptr;
  void* p = ptr ? heap_caps_realloc(ptr, nsize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : heap_caps_malloc(nsize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) p = ptr ? heap_caps_realloc(ptr, nsize, MALLOC_CAP_8BIT) : heap_caps_malloc(nsize, MALLOC_CAP_8BIT);
  if (p) m->used += nsize - old;
  return p;
}

inline int I(lua_State* L, int i) { return (int)luaL_checknumber(L, i); }
inline uint16_t C(lua_State* L, int i) { return (uint16_t)(int)luaL_checknumber(L, i); }
inline FontId font(lua_State* L, int i) { int s = (int)luaL_optnumber(L, i, 1); return s <= 0 ? F_TINY : s == 1 ? F_SMALL : s == 2 ? F_MED : s == 3 ? F_BIG : F_HUGE; }

class LuaScreen : public ui::Screen {
 public:
  lua_State* L = nullptr; Mem mem; String dir, id, name; bool failed = false; String err;
  uint32_t deadline = 0; uint32_t acc = 0; bool hasTick = false, hasDraw = false, hasTouch = false, hasBack = false, hasExit = false;

  explicit LuaScreen(const String& d) : dir(d) { id = storage::baseName(d); name = id; }
  ~LuaScreen() { led::release(); if (L) { call("exit", 0, 200); lua_close(L); L = nullptr; } if (cur == this) cur = nullptr; }

  static void hook(lua_State* L, lua_Debug*) { if (cur && millis() > cur->deadline) luaL_error(L, "script took too long"); }
  void budget(uint32_t ms) { deadline = millis() + ms; }

  void fail(const String& m) { failed = true; err = m; fps = 0; keepAwake = false; ui::invalidate(); }

  // call global function `fn` with n already-pushed args below it? (we push fn ourselves)
  bool call(const char* fn, int nargs, uint32_t ms, int nret = 0) {
    if (!L || failed) { lua_pop(L, nargs); return false; }
    int base = lua_gettop(L) - nargs;
    lua_getglobal(L, fn);
    if (!lua_isfunction(L, -1)) { lua_settop(L, base); return false; }
    lua_insert(L, base + 1);
    budget(ms);
    LuaScreen* prev = cur; cur = this;                     // API functions and the time-budget hook look at `cur`
    int rc = lua_pcall(L, nargs, nret, 0);
    cur = prev;
    if (rc != LUA_OK) { fail(String(lua_tostring(L, -1) ? lua_tostring(L, -1) : "error")); lua_settop(L, base); return false; }
    return true;
  }

  void onEnter() override {
    cur = this; L = lua_newstate(lalloc, &mem);
    if (!L) { fail("Out of memory"); return; }
    lua_sethook(L, hook, LUA_MASKCOUNT, 4000);
    static const luaL_Reg libs[] = {{"_G", luaopen_base}, {LUA_STRLIBNAME, luaopen_string}, {LUA_TABLIBNAME, luaopen_table},
                                    {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8}, {LUA_COLIBNAME, luaopen_coroutine}, {nullptr, nullptr}};
    for (auto* l = libs; l->func; l++) { luaL_requiref(L, l->name, l->func, 1); lua_pop(L, 1); }
    lua_pushnil(L); lua_setglobal(L, "dofile"); lua_pushnil(L); lua_setglobal(L, "loadfile");
    registerApi();
    String src;
    if (!storage::readFile(dir + "/main.lua", src, 400 * 1024)) { fail("Cannot read main.lua"); return; }
    { appstore::Manifest mf; if (appstore::parseHeader(src, mf) && mf.name.length()) name = mf.name; }
    budget(4000);
    if (luaL_loadbuffer(L, src.c_str(), src.length(), "main.lua") != LUA_OK || lua_pcall(L, 0, 0, 0) != LUA_OK) { fail(lua_tostring(L, -1)); return; }
    call("init", 0, 4000);
    ui::invalidate();
  }
  void onLeave() override {}

  void draw() override {
    if (failed) {
      ui::bg(); ui::appBar("App error");
      std::vector<String> ln; gfx::wrap(err, 216, F_SMALL, ln);
      for (size_t i = 0; i < ln.size() && i < 12; i++) gfx::text(12, ui::BODY_Y + 14 + i * 17, ln[i], F_SMALL, col::BAD, 0);
      gfx::text(12, ui::CY + ui::CH - 14, "Press Back to close", F_SMALL, col::TEXT2, 0);
      return;
    }
    gfx::clip(ui::CY, ui::CY + ui::CH - 1);
    gfx::fill(0, ui::CY, SCR_W, ui::CH, col::BG);
    call("draw", 0, 150);
    gfx::unclip();
  }
  void onTouch(const TouchEvt& e) override {
    if (failed) return;
    lua_pushstring(L, e.ph == TouchEvt::DOWN ? "down" : e.ph == TouchEvt::MOVE ? "move" : "up");
    lua_pushnumber(L, e.x); lua_pushnumber(L, e.y - ui::CY);
    call("touch", 3, 150);
  }
  void onTick(uint32_t dt) override {
    if (failed || !L) return;
    if (!fps) return;
    acc += dt;
    if (acc >= 1000u / fps) { lua_pushnumber(L, acc); acc = 0; call("tick", 1, 150); }
  }
  bool onBack() override {
    if (failed || !L) return false;
    lua_getglobal(L, "back");
    bool isF = lua_isfunction(L, -1); lua_pop(L, 1);
    if (!isF) return false;
    if (!call("back", 0, 150, 1)) return false;
    bool handled = lua_toboolean(L, -1); lua_pop(L, 1);
    return handled;
  }

  // ---------------------------------------------------------------- Lua API
  static bool safeName(const char* n) {
    if (!n || !*n || strlen(n) > 60 || n[0] == '/') return false;
    if (strstr(n, "..") || strchr(n, '\\')) return false;
    for (const char* p = n; *p; p++) if (!(isalnum((unsigned char)*p) || *p == '_' || *p == '-' || *p == '.' || *p == '/')) return false;
    return true;
  }
  String dataPath(lua_State* L, int i) {
    const char* n = luaL_checkstring(L, i);
    if (!safeName(n)) luaL_error(L, "bad file name");
    return dir + "/data/" + n;
  }

  void registerApi() {
    // gfx
    static const luaL_Reg g[] = {
      {"clear", [](lua_State* L) { gfx::fill(0, ui::CY, SCR_W, ui::CH, C(L, 1)); return 0; }},
      {"rgb", [](lua_State* L) { lua_pushinteger(L, RGB(I(L, 1), I(L, 2), I(L, 3))); return 1; }},
      {"fill", [](lua_State* L) { gfx::fill(I(L, 1), I(L, 2) + ui::CY, I(L, 3), I(L, 4), C(L, 5)); return 0; }},
      {"rect", [](lua_State* L) { gfx::squircleRing(I(L, 1), I(L, 2) + ui::CY, I(L, 3), I(L, 4), 0, 1, C(L, 5)); return 0; }},
      {"rrect", [](lua_State* L) { gfx::squircle(I(L, 1), I(L, 2) + ui::CY, I(L, 3), I(L, 4), I(L, 5), C(L, 6)); return 0; }},
      {"line", [](lua_State* L) { gfx::line(I(L, 1), I(L, 2) + ui::CY, I(L, 3), I(L, 4) + ui::CY, 1.4f, C(L, 5)); return 0; }},
      {"circle", [](lua_State* L) { gfx::ring(I(L, 1), I(L, 2) + ui::CY, I(L, 3) + 0.5f, I(L, 3) - 0.8f, C(L, 4)); return 0; }},
      {"disc", [](lua_State* L) { gfx::disc(I(L, 1), I(L, 2) + ui::CY, I(L, 3) + 0.5f, C(L, 4)); return 0; }},
      {"tri", [](lua_State* L) { gfx::tri(I(L, 1), I(L, 2) + ui::CY, I(L, 3), I(L, 4) + ui::CY, I(L, 5), I(L, 6) + ui::CY, C(L, 7)); return 0; }},
      {"pixel", [](lua_State* L) { gfx::fill(I(L, 1), I(L, 2) + ui::CY, 1, 1, C(L, 3)); return 0; }},
      {"text", [](lua_State* L) { gfx::text(I(L, 1), I(L, 2) + ui::CY, luaL_checkstring(L, 3), font(L, 5), C(L, 4), (int)luaL_optnumber(L, 6, 0)); return 0; }},
      {"textw", [](lua_State* L) { lua_pushinteger(L, gfx::textW(luaL_checkstring(L, 1), font(L, 2))); return 1; }},
      {nullptr, nullptr}};
    luaL_newlib(L, g);
    lua_pushinteger(L, SCR_W); lua_setfield(L, -2, "W"); lua_pushinteger(L, ui::CH); lua_setfield(L, -2, "H");
    struct { const char* n; uint16_t c; } cs[] = {{"bg", col::BG}, {"surface", col::SURFACE}, {"text", col::TEXT}, {"dim", col::TEXT2}, {"accent", col::ACCENT},
                                                 {"good", col::GOOD}, {"warn", col::WARN}, {"bad", col::BAD}, {"white", col::WHITE}, {"black", col::BLACK}};
    lua_newtable(L);                                   // gfx.col.bg / surface / text / dim / accent / good / warn / bad / white / black
    for (auto& c : cs) { lua_pushinteger(L, c.c); lua_setfield(L, -2, c.n); }
    lua_setfield(L, -2, "col");
    lua_setglobal(L, "gfx");

    // app
    static const luaL_Reg a[] = {
      {"exit", [](lua_State*) { if (cur) { LuaScreen* s = cur; ui::pop(); (void)s; } return 0; }},
      {"redraw", [](lua_State*) { ui::invalidate(); return 0; }},
      {"fps", [](lua_State* L) { int f = constrain((int)luaL_checknumber(L, 1), 0, 60); if (cur) { cur->fps = f; cur->keepAwake = f > 0; } return 0; }},
      {"toast", [](lua_State* L) { ui::toast(luaL_checkstring(L, 1)); return 0; }},
      {"notify", [](lua_State* L) { ui::notify(cur ? cur->name : "App", luaL_checkstring(L, 1), luaL_optstring(L, 2, "")); return 0; }},
      {"input", [](lua_State* L) {          // app.input(title, initial, callback [, password])
        luaL_checktype(L, 3, LUA_TFUNCTION); lua_pushvalue(L, 3); int ref = luaL_ref(L, LUA_REGISTRYINDEX);
        String title = luaL_checkstring(L, 1), init = luaL_optstring(L, 2, ""); bool pw = lua_toboolean(L, 4);
        LuaScreen* s = cur;
        ui::textInput(title, init, [s, ref](const String& t) {
          if (!s->L) return; lua_rawgeti(s->L, LUA_REGISTRYINDEX, ref); lua_pushstring(s->L, t.c_str()); s->budget(300);
          LuaScreen* prev = cur; cur = s; int rc = lua_pcall(s->L, 1, 0, 0); cur = prev;
          if (rc != LUA_OK) s->fail(lua_tostring(s->L, -1)); luaL_unref(s->L, LUA_REGISTRYINDEX, ref); ui::invalidate(); }, pw, false);
        return 0; }},
      {nullptr, nullptr}};
    luaL_newlib(L, a);
    lua_pushstring(L, id.c_str()); lua_setfield(L, -2, "id"); lua_pushstring(L, dir.c_str()); lua_setfield(L, -2, "dir");
    lua_setglobal(L, "app");

    // time
    static const luaL_Reg t[] = {
      {"ms", [](lua_State* L) { lua_pushinteger(L, (lua_Integer)(millis() & 0x7FFFFFFF)); return 1; }},
      {"now", [](lua_State* L) { lua_pushinteger(L, (lua_Integer)time(nullptr)); return 1; }},
      {"fmt", [](lua_State* L) { time_t tt = (time_t)luaL_optnumber(L, 2, (lua_Number)time(nullptr)); struct tm lt; localtime_r(&tt, &lt); char b[64]; strftime(b, sizeof b, luaL_checkstring(L, 1), &lt); lua_pushstring(L, b); return 1; }},
      {"valid", [](lua_State* L) { lua_pushboolean(L, net::timeValid()); return 1; }},
      {nullptr, nullptr}};
    luaL_newlib(L, t); lua_setglobal(L, "time");

    // net
    static const luaL_Reg n[] = {
      {"connected", [](lua_State* L) { lua_pushboolean(L, net::connected()); return 1; }},
      {"ip", [](lua_State* L) { lua_pushstring(L, net::ip().c_str()); return 1; }},
      {"get", [](lua_State* L) {            // body, status  | nil, error
        String body; int code = 0; uint32_t t0 = millis();
        bool ok = net::httpGet(luaL_checkstring(L, 1), body, code, 32768, 10000);
        if (cur) cur->deadline += millis() - t0;
        if (!ok) { lua_pushnil(L); lua_pushstring(L, net::lastError().c_str()); return 2; }
        lua_pushlstring(L, body.c_str(), body.length()); lua_pushinteger(L, code); return 2; }},
      {nullptr, nullptr}};
    luaL_newlib(L, n); lua_setglobal(L, "net");

    // fs (sandboxed to <app>/data)
    static const luaL_Reg f[] = {
      {"read", [](lua_State* L) { String s; if (!cur || !storage::readFile(cur->dataPath(L, 1), s, 65536)) { lua_pushnil(L); return 1; } lua_pushlstring(L, s.c_str(), s.length()); return 1; }},
      {"write", [](lua_State* L) { size_t n; const char* d = luaL_checklstring(L, 2, &n); String p = cur->dataPath(L, 1); int sl = p.lastIndexOf('/'); storage::mkdirs(p.substring(0, sl)); lua_pushboolean(L, storage::writeFile(p, (const uint8_t*)d, n)); return 1; }},
      {"append", [](lua_State* L) { String p = cur->dataPath(L, 1); int sl = p.lastIndexOf('/'); storage::mkdirs(p.substring(0, sl)); lua_pushboolean(L, storage::appendFile(p, luaL_checkstring(L, 2))); return 1; }},
      {"exists", [](lua_State* L) { lua_pushboolean(L, storage::exists(cur->dataPath(L, 1))); return 1; }},
      {"remove", [](lua_State* L) { lua_pushboolean(L, storage::remove(cur->dataPath(L, 1))); return 1; }},
      {"list", [](lua_State* L) { std::vector<storage::DirEntry> es; storage::listDir(cur->dir + "/data", es); lua_newtable(L); int i = 1; for (auto& e : es) { lua_pushstring(L, e.name.c_str()); lua_rawseti(L, -2, i++); } return 1; }},
      {nullptr, nullptr}};
    luaL_newlib(L, f); lua_setglobal(L, "fs");

    // led (onboard RGB LED; override is dropped when the app exits)
    static const luaL_Reg ld[] = {
      {"set", [](lua_State* L) { led::set(constrain(I(L, 1), 0, 255), constrain(I(L, 2), 0, 255), constrain(I(L, 3), 0, 255)); return 0; }},
      {"off", [](lua_State*) { led::off(); return 0; }},
      {"release", [](lua_State*) { led::release(); return 0; }},
      {nullptr, nullptr}};
    luaL_newlib(L, ld); lua_setglobal(L, "led");

    // sys
    static const luaL_Reg s[] = {
      {"heap", [](lua_State* L) { lua_pushinteger(L, ESP.getFreeHeap()); return 1; }},
      {"mem", [](lua_State* L) { lua_pushinteger(L, cur ? cur->mem.used : 0); return 1; }},
      {nullptr, nullptr}};
    luaL_newlib(L, s); lua_setglobal(L, "sys");

    // print -> serial,  require -> <app dir>/<name>.lua
    lua_pushcfunction(L, [](lua_State* L) { int n = lua_gettop(L); for (int i = 1; i <= n; i++) { size_t l; const char* s = luaL_tolstring(L, i, &l); Serial.print(s); Serial.print(i < n ? "\t" : "\n"); lua_pop(L, 1); } return 0; });
    lua_setglobal(L, "print");
    lua_pushcfunction(L, [](lua_State* L) {
      const char* nm = luaL_checkstring(L, 1); if (!safeName(nm) || !cur) luaL_error(L, "bad module name");
      lua_getfield(L, LUA_REGISTRYINDEX, "_MODS"); if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_newtable(L); lua_pushvalue(L, -1); lua_setfield(L, LUA_REGISTRYINDEX, "_MODS"); }
      lua_getfield(L, -1, nm); if (!lua_isnil(L, -1)) return 1; lua_pop(L, 1);
      String src; if (!storage::readFile(cur->dir + "/" + nm + ".lua", src, 200 * 1024)) luaL_error(L, "module '%s' not found", nm);
      if (luaL_loadbuffer(L, src.c_str(), src.length(), nm) != LUA_OK) lua_error(L);
      lua_call(L, 0, 1); if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_pushboolean(L, 1); }
      lua_pushvalue(L, -1); lua_setfield(L, -3, nm); return 1; });
    lua_setglobal(L, "require");
  }
};
}  // namespace

namespace apps {
ui::Screen* makeLua(const String& dir) { return new LuaScreen(dir); }
}
