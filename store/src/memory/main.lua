--@id memory
--@name Memory Match
--@version 1.0.0
--@author ESP Mobile
--@desc Find all eight pairs in as few moves as you can.
--@glyph Q
--@color #00ACC1

local cards, open, matched, moves, wait, best
local sy = { "A","B","C","D","E","F","G","H" }
local cc = {}
for i = 1, 8 do cc[i] = gfx.rgb(60 + (i * 53) % 190, 70 + (i * 97) % 180, 80 + (i * 29) % 170) end
local function reset()
  cards = {}; for i = 1, 8 do cards[#cards + 1] = i; cards[#cards + 1] = i end
  for i = #cards, 2, -1 do local j = math.random(1, i); cards[i], cards[j] = cards[j], cards[i] end
  open, matched, moves, wait = {}, {}, 0, 0
end
function init() math.randomseed(time.ms()); best = tonumber(fs.read("best") or "0") or 0; reset(); app.fps(0) end
local function won() local n = 0; for _ in pairs(matched) do n = n + 1 end return n == 16 end
function draw()
  gfx.text(10, 16, "Moves " .. moves, gfx.col.text, 2, 0); gfx.text(230, 16, best > 0 and ("Best " .. best) or "", gfx.col.dim, 1, 2)
  for i = 1, 16 do
    local x, y = 8 + ((i - 1) % 4) * 58, 34 + ((i - 1) // 4) * 58
    local up = matched[i] or open[1] == i or open[2] == i
    gfx.rrect(x, y, 54, 54, 10, up and cc[cards[i]] or gfx.col.surface)
    if up then gfx.text(x + 27, y + 27, sy[cards[i]], gfx.col.white, 3, 1) end
  end
  if won() then gfx.rrect(30, 110, 180, 50, 12, gfx.col.black); gfx.text(120, 135, "Done in " .. moves .. "! Tap", gfx.col.good, 2, 1) end
end
function tick(ms)
  wait = wait - ms
  if wait <= 0 then app.fps(0); if #open == 2 then
    if cards[open[1]] == cards[open[2]] then matched[open[1]] = true; matched[open[2]] = true end
    open = {}
    if won() and (best == 0 or moves < best) then best = moves; fs.write("best", tostring(best)) end
    app.redraw() end end
end
function touch(p, x, y)
  if p ~= "up" then return end
  if won() then reset(); app.redraw(); return end
  if #open >= 2 then return end
  local c, r = (x - 8) // 58, (y - 34) // 58
  if c < 0 or c > 3 or r < 0 or r > 3 then return end
  local i = r * 4 + c + 1
  if matched[i] or open[1] == i then return end
  open[#open + 1] = i
  if #open == 2 then moves = moves + 1; wait = 700; app.fps(10) end
  app.redraw()
end
