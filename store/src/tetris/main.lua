--@id tetris
--@name Tetris
--@version 1.0.0
--@author ESP Mobile
--@desc Falling blocks. Buttons on the right: left, right, rotate, drop.
--@glyph T
--@color #7B1FA2

local W, H, CS, OX, OY = 10, 20, 13, 4, 8
local shapes = {
  { {-1,0},{0,0},{1,0},{2,0} }, { {0,0},{1,0},{0,1},{1,1} }, { {-1,0},{0,0},{1,0},{0,1} },
  { {0,0},{1,0},{-1,1},{0,1} }, { {-1,0},{0,0},{0,1},{1,1} }, { {-1,0},{0,0},{1,0},{-1,1} }, { {-1,0},{0,0},{1,0},{1,1} } }
local colr = { gfx.rgb(0,188,212), gfx.rgb(253,216,53), gfx.rgb(171,71,188), gfx.rgb(102,187,106), gfx.rgb(239,83,80), gfx.rgb(66,165,245), gfx.rgb(255,167,38) }
local grid, cur, cx, cy, kind, score, lines, acc, state, nxt
local function cells(c, x, y) local t = {}; for i, p in ipairs(c) do t[i] = { x + p[1], y + p[2] } end return t end
local function ok(c, x, y) for _, p in ipairs(cells(c, x, y)) do
  if p[1] < 0 or p[1] >= W or p[2] >= H or (p[2] >= 0 and grid[p[2] * W + p[1] + 1] ~= 0) then return false end end return true end
local function spawn()
  kind = nxt or math.random(1, 7); nxt = math.random(1, 7)
  cur = {}; for i, p in ipairs(shapes[kind]) do cur[i] = { p[1], p[2] } end
  cx, cy = 4, 0
  if not ok(cur, cx, cy) then state = "over" end
end
local function reset() grid = {}; for i = 1, W * H do grid[i] = 0 end; score, lines, acc, state, nxt = 0, 0, 0, "play"; spawn() end
local function lock()
  for _, p in ipairs(cells(cur, cx, cy)) do if p[2] >= 0 then grid[p[2] * W + p[1] + 1] = kind end end
  local n = 0
  for r = H - 1, 0, -1 do
    local full = true; for c = 1, W do if grid[r * W + c] == 0 then full = false; break end end
    if full then n = n + 1; for rr = r, 1, -1 do for c = 1, W do grid[rr * W + c] = grid[(rr - 1) * W + c] end end
      for c = 1, W do grid[c] = 0 end; r = r + 1 end
  end
  lines = lines + n; score = score + ({ 0, 100, 300, 500, 800 })[n + 1]
  spawn()
end
local function rot() if kind == 2 then return end
  local n = {}; for i, p in ipairs(cur) do n[i] = { -p[2], p[1] } end
  for _, dx in ipairs({ 0, -1, 1, -2, 2 }) do if ok(n, cx + dx, cy) then cur, cx = n, cx + dx; return end end end
local function step() if ok(cur, cx, cy + 1) then cy = cy + 1 else lock() end end
function init() math.randomseed(time.ms()); reset(); app.fps(30) end
function tick(ms)
  if state ~= "play" then return end
  acc = acc + ms
  local per = math.max(120, 700 - (lines // 10) * 60)
  if acc >= per then acc = 0; step(); app.redraw() end
end
local function blk(c, r, k) gfx.rrect(OX + c * CS, OY + r * CS, CS - 1, CS - 1, 3, colr[k]) end
function draw()
  gfx.rect(OX - 1, OY - 1, W * CS + 2, H * CS + 2, gfx.col.dim)
  for r = 0, H - 1 do for c = 0, W - 1 do local k = grid[r * W + c + 1]; if k ~= 0 then blk(c, r, k) end end end
  if state == "play" then for _, p in ipairs(cells(cur, cx, cy)) do if p[2] >= 0 then blk(p[1], p[2], kind) end end end
  gfx.text(140, 16, "Score " .. score, gfx.col.text, 1, 0); gfx.text(140, 34, "Lines " .. lines, gfx.col.dim, 1, 0)
  for _, p in ipairs(shapes[nxt]) do gfx.rrect(180 + p[1] * 10, 56 + p[2] * 10, 9, 9, 2, colr[nxt]) end
  local bs = { { 140, 100, 46, 40, "<" }, { 190, 100, 46, 40, ">" }, { 140, 146, 96, 40, "Rotate" }, { 140, 192, 96, 40, "Drop" } }
  for _, b in ipairs(bs) do gfx.rrect(b[1], b[2], b[3], b[4], 10, gfx.col.surface); gfx.text(b[1] + b[3] // 2, b[2] + 20, b[5], gfx.col.text, 2, 1) end
  gfx.rrect(140, 238, 96, 28, 10, gfx.col.accent); gfx.text(188, 252, state == "over" and "Game over - New" or "New game", gfx.col.white, 1, 1)
end
function touch(p, x, y)
  if p ~= "down" or x < 140 then return end
  if y >= 238 then reset()
  elseif state == "play" then
    if y >= 100 and y < 140 then local d = x < 188 and -1 or 1; if ok(cur, cx + d, cy) then cx = cx + d end
    elseif y >= 146 and y < 186 then rot()
    elseif y >= 192 and y < 232 then while ok(cur, cx, cy + 1) do cy = cy + 1; score = score + 1 end; lock() end
  end
  app.redraw()
end
