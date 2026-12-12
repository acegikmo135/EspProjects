--@id calendar
--@name Calendar
--@version 1.0.0
--@author ESP Mobile
--@desc Month view with today highlighted. Swipe or use arrows to change month.
--@glyph C
--@color #D81B60

local y, m, ty, tm, td
local names = { "January","February","March","April","May","June","July","August","September","October","November","December" }
local function dim(yy, mm) local d = { 31,28,31,30,31,30,31,31,30,31,30,31 }
  if mm == 2 and (yy % 4 == 0 and (yy % 100 ~= 0 or yy % 400 == 0)) then return 29 end return d[mm] end
local function dow(yy, mm, dd) local t = { 0,3,2,5,0,3,5,1,4,6,2,4 }; if mm < 3 then yy = yy - 1 end
  return (yy + yy // 4 - yy // 100 + yy // 400 + t[mm] + dd) % 7 end
function init()
  ty, tm, td = 2025, 1, 1
  if time.valid() then local a, b, c = time.fmt("%Y-%m-%d"):match("(%d+)-(%d+)-(%d+)"); if a then ty, tm, td = tonumber(a), tonumber(b), tonumber(c) end end
  y, m = ty, tm; app.fps(0)
end
local function go(d) m = m + d; if m < 1 then m, y = 12, y - 1 elseif m > 12 then m, y = 1, y + 1 end app.redraw() end
function draw()
  gfx.rrect(6, 6, 40, 32, 10, gfx.col.surface); gfx.text(26, 22, "<", gfx.col.text, 2, 1)
  gfx.rrect(194, 6, 40, 32, 10, gfx.col.surface); gfx.text(214, 22, ">", gfx.col.text, 2, 1)
  gfx.text(120, 16, names[m], gfx.col.text, 2, 1); gfx.text(120, 34, tostring(y), gfx.col.dim, 1, 1)
  local wd = { "Su","Mo","Tu","We","Th","Fr","Sa" }
  for i = 1, 7 do gfx.text((i - 1) * 34 + 17, 52, wd[i], i == 1 and gfx.col.bad or gfx.col.dim, 1, 1) end
  local first, n = dow(y, m, 1), dim(y, m)
  for d = 1, n do
    local idx = first + d - 1; local c, r = idx % 7, idx // 7
    local x, yy = c * 34 + 17, 76 + r * 34
    if y == ty and m == tm and d == td then gfx.disc(x, yy, 14, gfx.col.accent) end
    gfx.text(x, yy, tostring(d), (y == ty and m == tm and d == td) and gfx.col.white or (c == 0 and gfx.col.bad or gfx.col.text), 1, 1)
  end
  gfx.rrect(80, 252, 80, 22, 8, gfx.col.surface); gfx.text(120, 263, "Today", gfx.col.text, 1, 1)
end
local sx
function touch(p, x, yy)
  if p == "down" then sx = x
  elseif p == "up" then
    if yy < 42 and x < 50 then go(-1) elseif yy < 42 and x > 190 then go(1)
    elseif yy > 248 then y, m = ty, tm; app.redraw()
    elseif sx and x - sx > 50 then go(-1) elseif sx and sx - x > 50 then go(1) end
  end
end
