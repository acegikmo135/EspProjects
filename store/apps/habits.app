--@id habits
--@name Habit Tracker
--@version 1.0.0
--@author ESP Mobile
--@desc Track 5 daily habits over the last 7 days with streaks. Tap a name to rename.
--@glyph H
--@color #8E24AA

local habits = {}
local function save() local t = {}; for _, h in ipairs(habits) do local d = {}; for k in pairs(h.days) do d[#d + 1] = k end; t[#t + 1] = h.name .. ";" .. table.concat(d, ",") end; fs.write("habits.txt", table.concat(t, "\n")) end
local function today() return time.now() // 86400 end
function init()
  local names = { "Exercise", "Read", "Water", "Sleep early", "Meditate" }
  local data = {}
  for line in (fs.read("habits.txt") or ""):gmatch("[^\n]+") do local n, d = line:match("^(.-);(.*)$"); if n then data[#data + 1] = { n, d } end end
  for i = 1, 5 do
    local h = { name = data[i] and data[i][1] or names[i], days = {} }
    if data[i] then for k in data[i][2]:gmatch("%d+") do h.days[tonumber(k)] = true end end
    habits[i] = h
  end
  app.fps(0)
end
local function streak(h) local d, n = today(), 0; if not h.days[d] then d = d - 1 end; while h.days[d] do n = n + 1; d = d - 1 end return n end
function draw()
  gfx.text(120, 14, "Habits", gfx.col.text, 2, 1)
  local t = today(); local dn = { "Th", "F", "Sa", "Su", "M", "Tu", "W" }
  for k = 0, 6 do local d = t - 6 + k; gfx.text(100 + k * 20, 38, dn[d % 7 + 1], k == 6 and gfx.col.accent or gfx.col.dim, 0, 1) end
  for i, h in ipairs(habits) do
    local y = 50 + (i - 1) * 46
    gfx.rrect(4, y, 232, 42, 8, gfx.col.surface)
    gfx.text(10, y + 14, h.name:sub(1, 11), gfx.col.text, 1, 0)
    gfx.text(10, y + 31, "streak " .. streak(h), gfx.col.warn, 0, 0)
    for k = 0, 6 do local d = t - 6 + k
      local x = 100 + k * 20
      if h.days[d] then gfx.rrect(x - 8, y + 12, 16, 16, 5, gfx.col.good) else gfx.rrect(x - 8, y + 12, 16, 16, 5, gfx.col.bg) end
    end
  end
  if not time.valid() then gfx.text(120, 270, "Clock not set: dates may be wrong", gfx.col.warn, 0, 1) end
end
function touch(p, x, y)
  if p ~= "up" then return end
  local i = (y - 50) // 46 + 1
  local h = habits[i]; if not h then return end
  if x < 90 then app.input("Habit name", h.name, function(s) if #s > 0 then h.name = s:gsub(";", ""); save(); app.redraw() end end)
  else local k = (x - 90) // 20; if k >= 0 and k <= 6 then local d = today() - 6 + k; h.days[d] = (not h.days[d]) or nil; save(); app.redraw() end end
end
