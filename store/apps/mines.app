--@id mines
--@name Minesweeper
--@version 1.0.0
--@author ESP Mobile
--@desc Classic 8x7 minesweeper. Toggle Flag mode at the bottom.
--@glyph M
--@color #6D4C41

local COLS, ROWS, N, CS, OY = 8, 7, 8, 30, 34
local mine, shown, flag, state, flagmode, first, left
local nc = { gfx.rgb(25,118,210), gfx.rgb(56,142,60), gfx.rgb(211,47,47), gfx.rgb(74,20,140), gfx.rgb(191,54,12), gfx.rgb(0,131,143), gfx.rgb(0,0,0), gfx.rgb(97,97,97) }
local function idx(c, r) return r * COLS + c + 1 end
local function reset()
  mine, shown, flag = {}, {}, {}
  for i = 1, COLS * ROWS do mine[i] = false; shown[i] = false; flag[i] = false end
  state, first, left = "play", true, COLS * ROWS - N
end
local function count(c, r) local n = 0
  for dc = -1, 1 do for dr = -1, 1 do local cc, rr = c + dc, r + dr
    if (dc ~= 0 or dr ~= 0) and cc >= 0 and cc < COLS and rr >= 0 and rr < ROWS and mine[idx(cc, rr)] then n = n + 1 end end end
  return n end
local function place(sc, sr)
  local p = 0
  while p < N do local c, r = math.random(0, COLS - 1), math.random(0, ROWS - 1)
    if not mine[idx(c, r)] and not (math.abs(c - sc) <= 1 and math.abs(r - sr) <= 1) then mine[idx(c, r)] = true; p = p + 1 end end
end
local function reveal(c, r)
  local stack = { { c, r } }
  while #stack > 0 do
    local t = table.remove(stack); local cc, rr = t[1], t[2]
    local i = idx(cc, rr)
    if cc >= 0 and cc < COLS and rr >= 0 and rr < ROWS and not shown[i] and not flag[i] then
      shown[i] = true
      if not mine[i] then left = left - 1
        if count(cc, rr) == 0 then for dc = -1, 1 do for dr = -1, 1 do stack[#stack + 1] = { cc + dc, rr + dr } end end end end
    end
  end
end
function init() math.randomseed(time.ms()); reset(); app.fps(0) end
function draw()
  local nf = 0; for i = 1, COLS * ROWS do if flag[i] then nf = nf + 1 end end
  gfx.text(10, 16, "Mines " .. (N - nf), gfx.col.text, 2, 0)
  gfx.text(230, 16, state == "win" and "You win!" or state == "lose" and "Boom!" or "", state == "win" and gfx.col.good or gfx.col.bad, 2, 2)
  for r = 0, ROWS - 1 do for c = 0, COLS - 1 do
    local i, x, y = idx(c, r), c * CS, OY + r * CS
    if shown[i] then
      gfx.rrect(x + 1, y + 1, CS - 2, CS - 2, 4, mine[i] and gfx.col.bad or gfx.col.bg)
      gfx.rect(x + 1, y + 1, CS - 2, CS - 2, gfx.col.surface)
      if mine[i] then gfx.disc(x + 15, y + 15, 7, gfx.col.black) else local n = count(c, r); if n > 0 then gfx.text(x + 15, y + 15, tostring(n), nc[n], 2, 1) end end
    else
      gfx.rrect(x + 1, y + 1, CS - 2, CS - 2, 4, gfx.col.surface)
      if flag[i] then gfx.tri(x + 9, y + 7, x + 9, y + 19, x + 22, y + 13, gfx.col.bad); gfx.line(x + 9, y + 7, x + 9, y + 24, gfx.col.text)
      elseif state == "lose" and mine[i] then gfx.disc(x + 15, y + 15, 5, gfx.col.dim) end
    end
  end end
  gfx.rrect(10, 250, 105, 24, 8, flagmode and gfx.col.warn or gfx.col.surface); gfx.text(62, 262, flagmode and "Flag mode" or "Dig mode", gfx.col.white, 1, 1)
  gfx.rrect(125, 250, 105, 24, 8, gfx.col.accent); gfx.text(177, 262, "New", gfx.col.white, 1, 1)
end
function touch(p, x, y)
  if p ~= "up" then return end
  if y >= 246 then if x < 120 then flagmode = not flagmode else reset() end app.redraw(); return end
  if state ~= "play" or y < OY then return end
  local c, r = x // CS, (y - OY) // CS
  if c >= COLS or r >= ROWS then return end
  local i = idx(c, r)
  if shown[i] then return end
  if flagmode then flag[i] = not flag[i]
  elseif not flag[i] then
    if first then place(c, r); first = false end
    if mine[i] then shown[i] = true; state = "lose"
      for k = 1, COLS * ROWS do if mine[k] then shown[k] = true end end
    else reveal(c, r); if left <= 0 then state = "win" end end
  end
  app.redraw()
end
