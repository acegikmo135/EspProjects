--@id expenses
--@name Expenses
--@version 1.0.0
--@author ESP Mobile
--@desc Log spending as 'amount note' (e.g. 4.50 coffee). Totals for today and this month.
--@glyph E
--@color #00838F

local rows, scroll, dragy, moved = {}, 0, nil, false
local function money(c) local s = c < 0 and "-" or ""; c = math.abs(c); return string.format("%s%d.%02d", s, c // 100, c % 100) end
local function save() local t = {}; for _, r in ipairs(rows) do t[#t + 1] = r.day .. "|" .. r.c .. "|" .. r.note end; fs.write("log.txt", table.concat(t, "\n")) end
function init()
  for line in (fs.read("log.txt") or ""):gmatch("[^\n]+") do local d, c, n = line:match("^(%d+)|(-?%d+)|(.*)$"); if d then rows[#rows + 1] = { day = tonumber(d), c = tonumber(c), note = n } end end
  app.fps(0)
end
local function sums() local t, m = 0, 0; local d = time.now() // 86400
  for _, r in ipairs(rows) do if r.day == d then t = t + r.c end; if d - r.day < 30 then m = m + r.c end end return t, m end
function draw()
  local t, m = sums()
  gfx.rrect(6, 4, 228, 52, 10, gfx.col.surface)
  gfx.text(14, 18, "Today", gfx.col.dim, 1, 0); gfx.text(226, 18, money(t), gfx.col.text, 2, 2)
  gfx.text(14, 42, "Last 30 days", gfx.col.dim, 1, 0); gfx.text(226, 42, money(m), gfx.col.warn, 2, 2)
  gfx.rrect(6, 60, 108, 28, 10, gfx.col.accent); gfx.text(60, 74, "+ Expense", gfx.col.white, 1, 1)
  gfx.rrect(122, 60, 112, 28, 10, gfx.col.good); gfx.text(178, 74, "+ Income", gfx.col.white, 1, 1)
  for i = #rows, 1, -1 do
    local r = rows[i]; local y = 94 + (#rows - i) * 28 - scroll
    if y > 88 and y < gfx.H - 8 then
      gfx.rrect(6, y, 228, 25, 6, gfx.col.surface)
      gfx.text(12, y + 12, r.note:sub(1, 16), gfx.col.text, 1, 0)
      gfx.text(206, y + 12, money(r.c), r.c < 0 and gfx.col.good or gfx.col.text, 1, 2)
      gfx.text(228, y + 12, "x", gfx.col.bad, 1, 2)
    end
  end
  if #rows == 0 then gfx.text(120, 160, "No entries yet", gfx.col.dim, 1, 1) end
end
local function add(sign) app.input(sign < 0 and "Income: amount note" or "Expense: amount note", "", function(s)
  local a, n = s:match("^%s*([%d%.]+)%s*(.*)$"); local v = tonumber(a or "")
  if v then rows[#rows + 1] = { day = time.now() // 86400, c = sign * math.floor(v * 100 + 0.5), note = n ~= "" and n or (sign < 0 and "income" or "expense") }; save() else app.toast("Start with a number") end
  app.redraw() end) end
function touch(p, x, y)
  if p == "down" then dragy, moved = y, false
  elseif p == "move" and dragy then
    if math.abs(y - dragy) > 4 then moved = true end
    if moved then scroll = math.max(0, math.min(math.max(0, #rows * 28 - 170), scroll - (y - dragy))); dragy = y; app.redraw() end
  elseif p == "up" and not moved then
    if y >= 60 and y < 88 then add(x < 118 and 1 or -1)
    elseif y >= 94 and x > 200 then local i = #rows - (y - 94 + scroll) // 28; if rows[i] then table.remove(rows, i); save(); app.redraw() end end
  end
end
