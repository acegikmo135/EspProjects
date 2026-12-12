--@id convert
--@name Unit Converter
--@version 1.0.0
--@author ESP Mobile
--@desc Length, weight, volume, speed and temperature with a keypad.
--@glyph U
--@color #00796B

local cats = {
  { "Length", { "mm", "cm", "m", "km", "in", "ft", "yd", "mi" }, { .001, .01, 1, 1000, .0254, .3048, .9144, 1609.344 } },
  { "Weight", { "g", "kg", "oz", "lb", "st" }, { .001, 1, .028349523, .45359237, 6.35029 } },
  { "Volume", { "mL", "L", "tbsp", "cup", "pt", "gal" }, { .001, 1, .0147868, .2365882, .473176, 3.785412 } },
  { "Speed", { "m/s", "km/h", "mph", "kn" }, { 1, .277778, .44704, .514444 } },
  { "Temp", { "C", "F", "K" } },
}
local ci, fi, ti, str = 1, 3, 4, "1"
local function toBase(c, u, v) if c[1] == "Temp" then local n = c[2][u]; return n == "C" and v or n == "F" and (v - 32) * 5 / 9 or v - 273.15 end return v * c[3][u] end
local function fromBase(c, u, v) if c[1] == "Temp" then local n = c[2][u]; return n == "C" and v or n == "F" and v * 9 / 5 + 32 or v + 273.15 end return v / c[3][u] end
local function fmt(v) local s = string.format("%.6g", v); return s end
function init() fi, ti = 1, 2; app.fps(0) end
function draw()
  local c = cats[ci]
  for i, k in ipairs(cats) do gfx.rrect((i - 1) * 48 + 2, 2, 46, 24, 8, i == ci and gfx.col.accent or gfx.col.surface); gfx.text((i - 1) * 48 + 25, 14, k[1], gfx.col.white, 0, 1) end
  local v = tonumber(str) or 0
  local out = fromBase(c, ti, toBase(c, fi, v))
  gfx.rrect(6, 32, 228, 40, 8, gfx.col.surface); gfx.text(14, 52, str, gfx.col.text, 3, 0); gfx.rrect(180, 36, 50, 32, 8, gfx.col.accent); gfx.text(205, 52, c[2][fi], gfx.col.white, 1, 1)
  gfx.rrect(6, 78, 228, 40, 8, gfx.col.surface); gfx.text(14, 98, fmt(out), gfx.col.good, 3, 0); gfx.rrect(180, 82, 50, 32, 8, gfx.col.warn); gfx.text(205, 98, c[2][ti], gfx.col.white, 1, 1)
  local keys = { "7", "8", "9", "4", "5", "6", "1", "2", "3", ".", "0", "<" }
  for i, k in ipairs(keys) do local x, y = 6 + ((i - 1) % 3) * 78, 126 + ((i - 1) // 3) * 36
    gfx.rrect(x, y, 74, 32, 8, gfx.col.surface); gfx.text(x + 37, y + 16, k, gfx.col.text, 2, 1) end
end
function touch(p, x, y)
  if p ~= "up" then return end
  local c = cats[ci]
  if y < 28 then ci = math.max(1, math.min(#cats, x // 48 + 1)); fi, ti = 1, 2
  elseif y >= 32 and y < 72 and x >= 180 then fi = fi % #c[2] + 1
  elseif y >= 78 and y < 118 and x >= 180 then ti = ti % #c[2] + 1
  elseif y >= 126 and y < 270 then
    local k = ({ "7","8","9","4","5","6","1","2","3",".","0","<" })[((y - 126) // 36) * 3 + x // 78 + 1]
    if k == "<" then str = #str > 1 and str:sub(1, -2) or "0"
    elseif k == "." then if not str:find("%.") then str = str .. "." end
    elseif k and #str < 9 then str = (str == "0") and k or (str .. k) end
  end
  app.redraw()
end
