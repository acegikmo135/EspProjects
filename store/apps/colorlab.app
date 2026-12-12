--@id colorlab
--@name Color Lab
--@version 1.0.0
--@author ESP Mobile
--@desc Mix colours with RGB sliders. Shows hex and RGB565 values.
--@glyph P
--@color #C2185B

local rgb, drag = { 33, 150, 243 }, nil
local sc = { gfx.rgb(244, 67, 54), gfx.rgb(76, 175, 80), gfx.rgb(33, 150, 243) }
function init() math.randomseed(time.ms()); app.fps(0) end
function draw()
  local c = gfx.rgb(rgb[1], rgb[2], rgb[3])
  if led then led.set(rgb[1], rgb[2], rgb[3]) end
  gfx.rrect(6, 6, 228, 100, 14, c)
  local lum = rgb[1] + rgb[2] + rgb[3] > 380
  gfx.text(120, 40, string.format("#%02X%02X%02X", rgb[1], rgb[2], rgb[3]), lum and gfx.col.black or gfx.col.white, 4, 1)
  gfx.text(120, 80, string.format("RGB565  0x%04X", ((rgb[1] & 0xF8) << 8) | ((rgb[2] & 0xFC) << 3) | (rgb[3] >> 3)), lum and gfx.col.black or gfx.col.white, 1, 1)
  for i = 1, 3 do
    local y = 130 + (i - 1) * 40
    gfx.rrect(16, y, 208, 8, 4, gfx.col.surface)
    gfx.rrect(16, y, math.max(8, rgb[i] * 208 // 255), 8, 4, sc[i])
    gfx.disc(16 + rgb[i] * 208 // 255, y + 4, 11, gfx.col.white)
    gfx.text(120, y + 22, ({ "R", "G", "B" })[i] .. " " .. rgb[i], gfx.col.dim, 1, 1)
  end
  gfx.rrect(6, 250, 108, 24, 8, gfx.col.surface); gfx.text(60, 262, "Random", gfx.col.text, 1, 1)
  gfx.rrect(124, 250, 108, 24, 8, gfx.col.surface); gfx.text(178, 262, "Invert", gfx.col.text, 1, 1)
end
function touch(p, x, y)
  if p == "down" then
    if y >= 250 then
      if x < 120 then for i = 1, 3 do rgb[i] = math.random(0, 255) end else for i = 1, 3 do rgb[i] = 255 - rgb[i] end end
      drag = nil; app.redraw(); return end
    local i = (y - 120) // 40 + 1; drag = (i >= 1 and i <= 3) and i or nil
  elseif p == "up" then drag = nil end
  if drag and (p == "down" or p == "move") then rgb[drag] = math.max(0, math.min(255, (x - 16) * 255 // 208)); app.redraw() end
end
