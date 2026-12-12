ESPAPP1
@file main.lua 1140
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

@file store.lua 618
-- storage helper module (loaded with require "store")
local M = {}
function M.load()
  local t = { { name = "Counter 1", n = 0 }, { name = "Counter 2", n = 0 }, { name = "Counter 3", n = 0 }, { name = "Counter 4", n = 0 } }
  local s = fs.read("tally.txt")
  if s then
    local i = 1
    for name, n in s:gmatch("([^\t\n]*)\t(%-?%d+)\n") do
      if t[i] then t[i].name, t[i].n = name, tonumber(n) end
      i = i + 1
    end
  end
  return t
end
function M.save(t)
  local out = {}
  for _, c in ipairs(t) do out[#out + 1] = c.name .. "\t" .. c.n .. "\n" end
  fs.write("tally.txt", table.concat(out))
end
return M

