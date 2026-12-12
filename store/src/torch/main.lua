--@id torch
--@name Torch
--@version 1.0.0
--@author ESP Mobile
--@desc Full-screen lamp in white, warm, red and more, mirrored on the onboard RGB LED. Tap to change colour, bottom-left for strobe.
--@glyph L
--@color #FBC02D

local cols = { {255,255,255}, {255,214,153}, {255,60,40}, {80,255,120}, {70,130,255}, {255,190,0} }
local i, strobe, on = 1, false, true
function init() app.fps(0) end
function draw()
  local c = cols[i]
  if led then if on then led.set(c[1], c[2], c[3]) else led.off() end end
  local rgb = on and gfx.rgb(c[1], c[2], c[3]) or gfx.col.black
  gfx.fill(0, 0, gfx.W, gfx.H, rgb)
  local fg = (c[1] + c[2] + c[3] > 400) and gfx.col.black or gfx.col.white
  gfx.text(gfx.W // 2, 20, "Tap: colour", fg, 1, 1)
  gfx.rrect(10, gfx.H - 40, 90, 30, 10, fg)
  gfx.text(55, gfx.H - 25, strobe and "Strobe ON" or "Strobe", rgb, 1, 1)
end
function tick(ms) on = not on; app.redraw() end
function touch(p, x, y)
  if p ~= "up" then return end
  if y > gfx.H - 44 and x < 104 then strobe = not strobe; on = true; app.fps(strobe and 8 or 0)
  else i = i % #cols + 1; on = true end
  app.redraw()
end
