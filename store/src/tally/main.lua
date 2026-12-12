--@id tally
--@name Tally
--@version 1.0.0
--@author ESP Mobile
--@desc Four persistent tap counters. Tap a name to rename it. Example of a multi-file app bundle.
--@glyph T
--@color #F57C00

local store = require("store")
local c = {}

function init() c = store.load() end

function draw()
  for i, k in ipairs(c) do
    local y = (i - 1) * 66 + 6
    gfx.rrect(8, y, 224, 60, 12, gfx.col.surface)
    gfx.text(18, y + 18, k.name, gfx.col.dim, 1, 0)
    gfx.text(18, y + 42, tostring(k.n), gfx.col.text, 3, 0)
    gfx.rrect(142, y + 10, 40, 40, 20, gfx.rgb(183, 28, 28)); gfx.text(162, y + 29, "-", gfx.col.white, 3, 1)
    gfx.rrect(188, y + 10, 40, 40, 20, gfx.rgb(46, 125, 50)); gfx.text(208, y + 29, "+", gfx.col.white, 3, 1)
  end
end

function touch(phase, x, y)
  if phase ~= "up" then return end
  local i = (y - 6) // 66 + 1
  local k = c[i]; if not k then return end
  if x >= 188 then k.n = k.n + 1
  elseif x >= 142 then k.n = k.n - 1
  elseif x < 120 then
    app.input("Rename", k.name, function(t) if #t > 0 then k.name = t:sub(1, 14); store.save(c); app.redraw() end end)
    return
  end
  store.save(c); app.redraw()
end
