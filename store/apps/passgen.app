--@id passgen
--@name Password Generator
--@version 1.0.0
--@author ESP Mobile
--@desc Random passwords with length and character-set options.
--@glyph K
--@color #455A64

local len, up, dig, sym, pw = 16, true, true, true, ""
local function gen()
  local set = "abcdefghijklmnopqrstuvwxyz"
  if up then set = set .. "ABCDEFGHIJKLMNOPQRSTUVWXYZ" end
  if dig then set = set .. "0123456789" end
  if sym then set = set .. "!@#$%^&*-_=+?" end
  local t = {}; for i = 1, len do local k = math.random(1, #set); t[i] = set:sub(k, k) end
  pw = table.concat(t)
end
function init() math.randomseed(time.ms() + time.now()); gen(); app.fps(0) end
local function tog(x, y, label, on) gfx.rrect(x, y, 108, 30, 10, on and gfx.col.accent or gfx.col.surface); gfx.text(x + 54, y + 15, label, gfx.col.white, 1, 1) end
function draw()
  gfx.text(120, 16, "Password", gfx.col.dim, 1, 1)
  gfx.rrect(6, 28, 228, 90, 10, gfx.col.surface)
  for i = 0, 2 do gfx.text(120, 48 + i * 26, pw:sub(i * 8 + 1, i * 8 + 8), gfx.col.text, 2, 1) end
  gfx.text(14, 140, "Length " .. len, gfx.col.text, 2, 0)
  gfx.rrect(130, 124, 48, 32, 10, gfx.col.surface); gfx.text(154, 140, "-", gfx.col.text, 3, 1)
  gfx.rrect(184, 124, 48, 32, 10, gfx.col.surface); gfx.text(208, 140, "+", gfx.col.text, 3, 1)
  tog(6, 166, "A-Z", up); tog(126, 166, "0-9", dig); tog(6, 202, "!@#", sym)
  gfx.rrect(126, 202, 108, 30, 10, gfx.col.good); gfx.text(180, 217, "Generate", gfx.col.white, 1, 1)
  local bits = len * math.log(26 + (up and 26 or 0) + (dig and 10 or 0) + (sym and 13 or 0)) / math.log(2)
  gfx.text(120, 252, "~" .. math.floor(bits) .. " bits of entropy", gfx.col.dim, 1, 1)
end
function touch(p, x, y)
  if p ~= "up" then return end
  if y >= 124 and y < 156 then len = math.max(4, math.min(24, len + (x < 181 and -1 or 1)))
  elseif y >= 166 and y < 196 then if x < 120 then up = not up else dig = not dig end
  elseif y >= 202 and y < 232 then if x < 120 then sym = not sym end end
  gen(); app.redraw()
end
