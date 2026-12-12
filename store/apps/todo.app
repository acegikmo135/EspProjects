--@id todo
--@name To-Do
--@version 1.0.0
--@author ESP Mobile
--@desc Persistent to-do list. Tap to tick, X to delete, + to add.
--@glyph D
--@color #3949AB

local items, scroll, dragy, moved = {}, 0, nil, false
local function save() local t = {}; for _, it in ipairs(items) do t[#t + 1] = (it.done and "1" or "0") .. it.text end; fs.write("todo.txt", table.concat(t, "\n")) end
function init()
  items = {}
  for line in (fs.read("todo.txt") or ""):gmatch("[^\n]+") do items[#items + 1] = { done = line:sub(1, 1) == "1", text = line:sub(2) } end
  app.fps(0)
end
local function maxScroll() return math.max(0, #items * 40 - 200) end
function draw()
  gfx.text(12, 16, "To-Do (" .. #items .. ")", gfx.col.text, 2, 0)
  gfx.rrect(190, 4, 44, 26, 13, gfx.col.accent); gfx.text(212, 17, "+", gfx.col.white, 3, 1)
  if #items == 0 then gfx.text(120, 140, "Nothing to do - tap +", gfx.col.dim, 1, 1) end
  for i, it in ipairs(items) do
    local y = 36 + (i - 1) * 40 - scroll
    if y > 30 and y < gfx.H - 4 then
      gfx.rrect(6, y, 228, 36, 8, gfx.col.surface)
      gfx.circle(24, y + 18, 9, it.done and gfx.col.good or gfx.col.dim)
      if it.done then gfx.disc(24, y + 18, 5, gfx.col.good) end
      gfx.text(42, y + 18, it.text:sub(1, 22), it.done and gfx.col.dim or gfx.col.text, 1, 0)
      gfx.text(222, y + 18, "x", gfx.col.bad, 2, 1)
    end
  end
end
function touch(p, x, y)
  if p == "down" then dragy, moved = y, false
  elseif p == "move" and dragy then
    if math.abs(y - dragy) > 4 then moved = true end
    if moved then scroll = math.max(0, math.min(maxScroll(), scroll - (y - dragy))); dragy = y; app.redraw() end
  elseif p == "up" and not moved then
    if y < 34 then if x > 186 then app.input("New task", "", function(t) if #t > 0 then items[#items + 1] = { done = false, text = t }; save(); app.redraw() end end) end return end
    local i = (y - 36 + scroll) // 40 + 1
    if items[i] then if x > 206 then table.remove(items, i) else items[i].done = not items[i].done end save(); app.redraw() end
  end
end
