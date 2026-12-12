--@id paint
--@name Paint
--@version 1.0.0
--@author ESP Mobile
--@desc Finger painting with a colour palette and three brush sizes.
--@glyph P
--@color #E91E63

local palette = { gfx.rgb(244, 67, 54), gfx.rgb(255, 193, 7), gfx.rgb(76, 175, 80), gfx.rgb(33, 150, 243), gfx.rgb(156, 39, 176), gfx.col.black }
local sizes = { 1, 3, 5 }
local color, size = 6, 2
local segs, n = {}, 0            -- flat list: x1,y1,x2,y2,colour,size
local lx, ly
local BAR = 36

local function add(x1, y1, x2, y2)
  if n >= 2500 then               -- drop the oldest 200 segments
    table.move(segs, 200 * 6 + 1, n * 6, 1)
    for i = n * 6 - 1199, n * 6 do segs[i] = nil end
    n = n - 200
  end
  local b = n * 6
  segs[b + 1], segs[b + 2], segs[b + 3], segs[b + 4], segs[b + 5], segs[b + 6] = x1, y1, x2, y2, palette[color], sizes[size]
  n = n + 1
end

function init() app.fps(0) end

function draw()
  gfx.clear(gfx.col.white)
  for i = 0, n - 1 do
    local b = i * 6
    local x1, y1, x2, y2, c, s = segs[b + 1], segs[b + 2], segs[b + 3], segs[b + 4], segs[b + 5], segs[b + 6]
    for o = -(s // 2), s // 2 do
      gfx.line(x1 + o, y1, x2 + o, y2, c)
      if s > 1 then gfx.line(x1, y1 + o, x2, y2 + o, c) end
    end
  end
  local y = gfx.H - BAR
  gfx.fill(0, y, gfx.W, BAR, gfx.col.bg)
  for i, c in ipairs(palette) do
    gfx.rrect(8 + (i - 1) * 30, y + 6, 24, 24, 6, c)
    if i == color then gfx.rrect(5 + (i - 1) * 30, y + 3, 30, 30, 8, gfx.col.white); gfx.rrect(8 + (i - 1) * 30, y + 6, 24, 24, 6, c) end
  end
  gfx.disc(198, y + 18, 3 + sizes[size], gfx.col.text)
  gfx.text(224, y + 18, "X", gfx.col.bad, 2, 1)
end

function touch(phase, x, y)
  local barY = gfx.H - BAR
  if y >= barY then
    lx = nil
    if phase == "up" then
      if x < 186 then color = math.max(1, math.min(#palette, (x - 8) // 30 + 1))
      elseif x < 214 then size = size % #sizes + 1
      else segs, n = {}, 0 end
      app.redraw()
    end
    return
  end
  if phase == "down" then lx, ly = x, y; add(x, y, x, y)
  elseif phase == "move" and lx then add(lx, ly, x, y); lx, ly = x, y
  else lx = nil end
  app.redraw()
end
