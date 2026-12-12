--@id pong
--@name Pong
--@version 1.0.0
--@author ESP Mobile
--@desc Keep the ball alive. Drag to move the paddle.
--@glyph O
--@color #00ACC1

local W, H = gfx.W, gfx.H
local px, pw, py = W / 2, 56, H - 34
local bx, by, vx, vy, r = W / 2, H / 3, 0, 0, 6
local score, best, dead = 0, 0, true

local function reset()
  bx, by = W / 2, H / 3
  local a = (math.random() - 0.5) * 1.2
  local sp = 150
  vx, vy = sp * math.sin(a), sp * math.cos(a)
  score, dead = 0, false
end

function init()
  best = tonumber(fs.read("best.txt") or "0") or 0
  app.fps(30)
end

function tick(ms)
  if dead then return end
  local dt = ms / 1000
  bx, by = bx + vx * dt, by + vy * dt
  if bx < r then bx, vx = r, math.abs(vx) elseif bx > W - r then bx, vx = W - r, -math.abs(vx) end
  if by < r then by, vy = r, math.abs(vy) end
  if vy > 0 and by + r >= py and by + r <= py + 14 and math.abs(bx - px) <= pw / 2 + r then
    local off = (bx - px) / (pw / 2)
    local sp = math.sqrt(vx * vx + vy * vy) * 1.05
    local a = off * 1.0
    vx, vy = sp * math.sin(a), -sp * math.cos(a)
    by = py - r
    score = score + 1
  end
  if by > H + 10 then
    dead = true
    if score > best then best = score; fs.write("best.txt", tostring(best)) end
  end
end

function draw()
  gfx.text(12, 16, "Score " .. score, gfx.col.text, 2, 0)
  gfx.text(W - 12, 16, "Best " .. best, gfx.col.dim, 1, 2)
  gfx.rrect(px - pw / 2, py, pw, 8, 4, gfx.col.accent)
  gfx.disc(math.floor(bx), math.floor(by), r, gfx.col.white)
  if dead then
    gfx.rrect(30, 100, 180, 64, 12, gfx.col.surface)
    gfx.text(120, 122, score > 0 and "Game over" or "Pong", gfx.col.text, 2, 1)
    gfx.text(120, 148, "Tap to play", gfx.col.dim, 1, 1)
  end
end

function touch(phase, x, y)
  if dead then if phase == "up" then reset() end return end
  px = math.max(pw / 2, math.min(W - pw / 2, x))
end
