--@id rgblight
--@name RGB Light
--@version 1.0.0
--@author ESP Mobile
--@desc Control the onboard RGB LED: solid colour, breathe, rainbow, police, strobe, fire, SOS and party modes with speed control.
--@glyph R
--@color #FF6D00

local modes = { "Solid", "Breathe", "Rainbow", "Police", "Strobe", "Fire", "SOS", "Party", "Off" }
local mode, speed, rgb, t, drag = 1, 5, { 255, 120, 0 }, 0, nil
local morse = { {1,0},{1,0},{1,0},{0,1},{3,0},{3,0},{3,0},{0,1},{1,0},{1,0},{1,0},{0,5} }   -- on-length, then gap
local function hsv(h)
  h = (h % 360) / 60; local i = math.floor(h); local f = h - i; local q = 1 - f
  local r, g, b
  if i == 0 then r, g, b = 1, f, 0 elseif i == 1 then r, g, b = q, 1, 0 elseif i == 2 then r, g, b = 0, 1, f
  elseif i == 3 then r, g, b = 0, q, 1 elseif i == 4 then r, g, b = f, 0, 1 else r, g, b = 1, 0, q end
  return math.floor(r * 255), math.floor(g * 255), math.floor(b * 255)
end
local function out(r, g, b) if led then led.set(r, g, b) end end
function init() app.fps(30) end

local function frame()
  local s = speed / 5
  local k
  if mode == 1 then out(rgb[1], rgb[2], rgb[3])
  elseif mode == 2 then k = (1 - math.cos(t * 0.004 * s)) / 2; k = k * k; out(rgb[1] * k, rgb[2] * k, rgb[3] * k)
  elseif mode == 3 then out(hsv(t * 0.06 * s))
  elseif mode == 4 then local p = math.floor(t / (110 / s)) % 8
    if p == 0 or p == 2 then out(255, 0, 0) elseif p == 4 or p == 6 then out(0, 0, 255) else out(0, 0, 0) end
  elseif mode == 5 then if math.floor(t / (60 / s)) % 4 == 0 then out(255, 255, 255) else out(0, 0, 0) end
  elseif mode == 6 then k = 0.3 + 0.7 * math.random(); out(255 * k, 90 * k, 8 * k)
  elseif mode == 7 then
    local total = 0; for _, m in ipairs(morse) do total = total + m[1] + 1 + m[2] end
    local u, acc = 150 / s, 0; local tt = (t / u) % (total + 6); local on = false
    for _, m in ipairs(morse) do
      if tt >= acc and tt < acc + m[1] then on = true; break end
      acc = acc + m[1] + 1 + m[2]
    end
    if on then out(255, 255, 255) else out(0, 0, 0) end
  elseif mode == 8 then if math.floor(t / (400 / s)) % 2 == 0 then out(hsv(math.random(0, 359))) end
  else out(0, 0, 0) end
end

function tick(ms) t = t + ms; frame(); if mode == 8 or mode == 6 then app.redraw() end end

local function slider(y, label, v, max, col)
  gfx.rrect(16, y, 208, 8, 4, gfx.col.surface)
  gfx.rrect(16, y, math.max(8, v * 208 // max), 8, 4, col)
  gfx.disc(16 + v * 208 // max, y + 4, 10, gfx.col.white)
  gfx.text(16, y - 8, label .. " " .. v, gfx.col.dim, 0, 0)
end

function draw()
  gfx.text(120, 14, "RGB LED: " .. modes[mode], gfx.col.text, 2, 1)
  gfx.rrect(6, 26, 228, 26, 10, gfx.rgb(rgb[1], rgb[2], rgb[3]))
  for i, m in ipairs(modes) do
    local x, y = 6 + ((i - 1) % 3) * 78, 60 + ((i - 1) // 3) * 30
    gfx.rrect(x, y, 74, 26, 8, i == mode and gfx.col.accent or gfx.col.surface); gfx.text(x + 37, y + 13, m, gfx.col.white, 1, 1)
  end
  slider(168, "Red", rgb[1], 255, gfx.rgb(244, 67, 54))
  slider(198, "Green", rgb[2], 255, gfx.rgb(76, 175, 80))
  slider(228, "Blue", rgb[3], 255, gfx.rgb(33, 150, 243))
  slider(258, "Speed", speed, 10, gfx.col.warn)
  if not led then gfx.text(120, 150, "Needs firmware 1.0.5 or newer", gfx.col.bad, 1, 1) end
end

function touch(p, x, y)
  if p == "down" then
    drag = nil
    if y >= 60 and y < 150 then
      local c, r = (x - 6) // 78, (y - 60) // 30
      local i = r * 3 + c + 1
      if i >= 1 and i <= #modes and c <= 2 then mode = i; t = 0; app.redraw() end
      return
    end
    for k, sy in ipairs({ 168, 198, 228, 258 }) do if y >= sy - 12 and y < sy + 16 then drag = k end end
  elseif p == "up" then drag = nil end
  if drag and (p == "down" or p == "move") then
    local v = math.max(0, math.min(1, (x - 16) / 208))
    if drag <= 3 then rgb[drag] = math.floor(v * 255) else speed = math.max(1, math.floor(v * 10 + 0.5)) end
    app.redraw()
  end
end
