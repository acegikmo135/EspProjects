#!/usr/bin/env python3
"""Host-side test of the Lua app runtime: builds real Lua 5.4 (same sources + 32-bit config as the firmware),
generates stubs for the gfx/app/fs/net/time/sys API *from src/luaapp.cpp* (so stubs can't drift from the firmware),
checks argument types the way the C bindings do, then drives every app in store/src (init, draw, touch, tick)."""
import re, os, subprocess, sys, tempfile, json, glob
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
cpp = open(os.path.join(root, 'src', 'luaapp.cpp')).read()

# ---- parse API registrations: static const luaL_Reg NAME[] = {...}; luaL_newlib(L, NAME); ... lua_setglobal(L, "lib")
api = {}
for m in re.finditer(r'static const luaL_Reg (\w+)\[\] = \{(.*?)\{nullptr, nullptr\}\};\s*luaL_newlib\(L, \1\);(.*?)lua_setglobal\(L, "(\w+)"\)', cpp, re.S):
    arr, body, tail, lib = m.groups()
    fns = {}
    # split entries: {"name", [](lua_State* L) {...}},
    for e in re.finditer(r'\{"(\w+)", \[\]\(lua_State\*(?: L)?\) \{(.*?)\}\},\s*(?=\{"|\Z)', body + '\n{"', re.S):
        name, code = e.groups()
        req, opt = {}, {}
        for k in re.finditer(r'\b(?:I|C)\(L, (\d)\)', code): req[int(k.group(1))] = 'n'
        for k in re.finditer(r'luaL_checknumber\(L, (\d)\)', code): req[int(k.group(1))] = 'n'
        for k in re.finditer(r'luaL_check(?:l)?string\(L, (\d)', code): req[int(k.group(1))] = 's'
        for k in re.finditer(r'luaL_checktype\(L, (\d), LUA_TFUNCTION\)', code): req[int(k.group(1))] = 'f'
        for k in re.finditer(r'font\(L, (\d)\)', code): opt[int(k.group(1))] = 'n'
        for k in re.finditer(r'luaL_optnumber\(L, (\d)', code): opt[int(k.group(1))] = 'n'
        for k in re.finditer(r'luaL_optstring\(L, (\d)', code): opt[int(k.group(1))] = 's'
        fns[name] = {'req': req, 'opt': opt}
    api[lib] = fns
assert {'gfx', 'app', 'time', 'net', 'fs', 'sys'} <= set(api), api.keys()
assert 'text' in api['gfx'] and api['gfx']['text']['req'].get(4) == 'n', api['gfx']['text']  # colour is arg 4
colors = re.findall(r'\{"(\w+)", col::\w+\}', cpp)
print('parsed API:', {k: len(v) for k, v in api.items()}, 'colours:', colors)

tmp = tempfile.mkdtemp()
open(os.path.join(tmp, 'host.c'), 'w').write(r'''
#include <stdio.h>
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
int main(int argc, char** argv) {
  lua_State* L = luaL_newstate();
  luaL_requiref(L, "_G", luaopen_base, 1); luaL_requiref(L, "string", luaopen_string, 1); luaL_requiref(L, "table", luaopen_table, 1);
  luaL_requiref(L, "math", luaopen_math, 1); luaL_requiref(L, "utf8", luaopen_utf8, 1); luaL_requiref(L, "coroutine", luaopen_coroutine, 1);
  lua_pop(L, 6);
  lua_pushnil(L); lua_setglobal(L, "dofile"); lua_pushnil(L); lua_setglobal(L, "loadfile");
  if (luaL_dofile(L, argv[1])) { fprintf(stderr, "%s\n", lua_tostring(L, -1)); return 1; }
  return 0;
}''')
exe = os.path.join(tmp, 'luahost')
srcs = glob.glob(os.path.join(root, 'lib', 'lua', 'src', '*.c'))
subprocess.check_call(['gcc', '-O1', '-w', '-DLUA_32BITS=1', '-DLUA_USE_POSIX', '-I', os.path.join(root, 'lib', 'lua', 'src'), '-o', exe, os.path.join(tmp, 'host.c')] + srcs + ['-lm'])

prelude = '''
local API = %s
local COLORS = %s
local calls, errors = {}, {}
local clock, vfs = 1000, {}
local function chk(lib, fn, spec, ...)
  local args = {...}
  for i, t in pairs(spec.req) do
    local v = args[i]
    if t == 'n' and type(v) ~= 'number' then error(("%%s.%%s: arg %%d must be a number, got %%s"):format(lib, fn, i, type(v)), 3) end
    if t == 's' and type(v) ~= 'string' then error(("%%s.%%s: arg %%d must be a string, got %%s"):format(lib, fn, i, type(v)), 3) end
    if t == 'f' and type(v) ~= 'function' then error(("%%s.%%s: arg %%d must be a function, got %%s"):format(lib, fn, i, type(v)), 3) end
  end
  for i, t in pairs(spec.opt) do
    local v = args[i]
    if v ~= nil and t == 'n' and type(v) ~= 'number' then error(("%%s.%%s: optional arg %%d must be a number, got %%s"):format(lib, fn, i, type(v)), 3) end
  end
  calls[lib .. '.' .. fn] = (calls[lib .. '.' .. fn] or 0) + 1
end
for lib, fns in pairs(API) do
  _G[lib] = {}
  for fn, spec in pairs(fns) do _G[lib][fn] = function(...) chk(lib, fn, spec, ...) end end
end
gfx.W, gfx.H = 240, 276
gfx.col = {}; for _, c in ipairs(COLORS) do gfx.col[c] = 1234 end
gfx.rgb = function(r, g, b) chk('gfx', 'rgb', API.gfx.rgb, r, g, b); return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3) end
gfx.textw = function(s, sz) return #s * 8 end
time.ms = function() clock = clock + 33; return clock end
time.now = function() return 1800000000 end
time.fmt = function(f) return "12:00" end
time.valid = function() return true end
fs.read = function(n) return vfs[n] end
fs.write = function(n, d) vfs[n] = d; return true end
fs.append = function(n, d) vfs[n] = (vfs[n] or '') .. d; return true end
fs.exists = function(n) return vfs[n] ~= nil end
fs.list = function() local t = {}; for k in pairs(vfs) do t[#t + 1] = k end; return t end
net.connected = function() return false end
net.get = function() return nil, "offline" end
sys.heap = function() return 100000 end
local inputCb
app.input = function(title, init, cb) inputCb = cb end
app.id, app.dir = 'test', '/apps/test'
'''

def lit(o):
    if isinstance(o, dict):
        return '{' + ','.join('[%s]=%s' % (json.dumps(k) if not str(k).isdigit() else int(k), lit(v)) for k, v in o.items()) + '}'
    if isinstance(o, list):
        return '{' + ','.join(lit(v) for v in o) + '}'
    return json.dumps(o)

def run(appdir):
    d = os.path.join(root, 'store', 'src', appdir)
    script = prelude % (lit(api), lit(colors))
    files = {os.path.basename(f)[:-4]: open(f, encoding='utf8').read() for f in glob.glob(os.path.join(d, '*.lua'))}
    script += '\nlocal MODS = %s\n' % lit_files(files)
    script += r'''
local loaded = {}
function require(name) if loaded[name] then return loaded[name] end; local src = MODS[name]; if not src then error("module not found: " .. name) end
  local f = assert(load(src, name)); local r = f(); if r == nil then r = true end; loaded[name] = r; return r end
local main = assert(load(MODS.main, "main.lua")); main()
local function try(what, f, ...) local ok, e = pcall(f, ...); if not ok then print("FAIL " .. what .. ": " .. tostring(e)); error(e, 0) end end
if init then try("init", init) end
local function frame() try("draw", draw) end
frame()
local t0 = calls
local W, H = gfx.W, gfx.H
math.randomseed(42)
local function tap(x, y) if touch then try("touch", touch, "down", x, y); try("touch", touch, "move", x + 1, y + 1); try("touch", touch, "up", x + 1, y + 1) end end
for gy = 0, H, 23 do for gx = 0, W, 29 do tap(gx, gy); frame() end end        -- tap a grid over the whole screen
if touch then                                                                   -- long drags
  for k = 1, 5 do try("touch", touch, "down", 20, 20); for i = 1, 40 do try("touch", touch, "move", 20 + i * 5, 20 + (i * k * 7) % 200) end; try("touch", touch, "up", 200, 100); frame() end
end
if tick then for i = 1, 400 do try("tick", tick, 33); if i % 5 == 0 then frame() end; if touch and i % 50 == 0 then tap(math.random(0, W), math.random(0, H)) end end end
if back then try("back", back) end
if inputCb then try("input-cb", inputCb, "hello world") ; frame() end
local n = 0; for _ in pairs(calls) do n = n + 1 end
print("OK  distinct API calls used: " .. n)
'''
    p = os.path.join(tmp, appdir + '.lua'); open(p, 'w').write(script)
    r = subprocess.run([exe, p], capture_output=True, text=True)
    return r.returncode == 0, (r.stdout + r.stderr).strip()

def lit_files(files):
    return '{' + ','.join('[%s]=%s' % (json.dumps(k), '[==[' + v + ']==]') for k, v in files.items()) + '}'

bad = 0
for appdir in sorted(os.listdir(os.path.join(root, 'store', 'src'))):
    ok, out = run(appdir); bad += not ok
    print(('PASS' if ok else 'FAIL'), appdir, '-', out.splitlines()[-1] if out else '')
    if not ok: print(out)
# sandbox check
p = os.path.join(tmp, 'sb.lua'); open(p, 'w').write('assert(io==nil and os==nil and package==nil and debug==nil and dofile==nil and loadfile==nil, "sandbox leak"); assert(math.maxinteger==2147483647, "not 32-bit"); print("OK sandbox + 32-bit ints")')
r = subprocess.run([exe, p], capture_output=True, text=True); print(('PASS' if r.returncode == 0 else 'FAIL'), 'sandbox:', (r.stdout + r.stderr).strip()); bad += r.returncode != 0
sys.exit(1 if bad else 0)
