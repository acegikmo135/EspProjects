--@id dice
--@name Dice
--@version 1.1.0
--@author ESP Mobile
--@desc Roll one, two or three dice. Tap a die to roll.
--@glyph D
--@color #5E35B1

local count, vals, rolling, t0 = 2, { 1, 1, 1 }, 0, 0
local pips = {
  [1] = { { 0, 0 } }, [2] = { { -1, -1 }, { 1, 1 } }, [3] = { { -1, -1 }, { 0, 0 }, { 1, 1 } },
  [4] = { { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } }, [5] = { { -1, -1 }, { 1, -1 }, { 0, 0 }, { -1, 1 }, { 1, 1 } },
  [6] = { { -1, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 1, 1 } },
}

local function roll() for i = 1, 3 do vals[i] = math.random(1, 6) end end

function init() roll(); app.fps(0) end

local function die(cx, cy, s, v)
  gfx.rrect(cx - s, cy - s, 2 * s, 2 * s, 14, gfx.col.white)
  for _, p in ipairs(pips[v]) do gfx.disc(cx + p[1] * s * 0.5, cy + p[2] * s * 0.5, s // 6 + 2, gfx.col.black) end
end

function draw()
  local s = count == 1 and 60 or count == 2 and 48 or 36
  local total = 0
  for i = 1, count do
    local cx = gfx.W / 2 + (i - (count + 1) / 2) * (2 * s + 14)
    die(math.floor(cx), 110, s, vals[i]); total = total + vals[i]
  end
  gfx.text(gfx.W / 2, 200, "Total " .. total, gfx.col.text, 3, 1)
  gfx.text(gfx.W / 2, 232, rolling > 0 and "Rolling..." or "Tap a die to roll", gfx.col.dim, 1, 1)
  for i = 1, 3 do
    local x = 40 + (i - 1) * 62
    gfx.rrect(x, 248, 52, 24, 8, i == count and gfx.col.accent or gfx.col.surface)
    gfx.text(x + 26, 260, i .. (i == 1 and " die" or " dice"), gfx.col.white, 0, 1)
  end
end

function tick(ms)
  if rolling > 0 then
    roll(); rolling = rolling - 1
    if rolling == 0 then app.fps(0) end
    app.redraw()
  end
end

function touch(phase, x, y)
  if phase ~= "up" then return end
  if y >= 244 then
    local i = (x - 40) // 62 + 1
    if i >= 1 and i <= 3 then count = i end
  elseif rolling == 0 then rolling = 8; app.fps(15) end
  app.redraw()
end
