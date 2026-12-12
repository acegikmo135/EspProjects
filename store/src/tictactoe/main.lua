--@id tictactoe
--@name Tic-Tac-Toe
--@version 1.0.0
--@author ESP Mobile
--@desc Play X against an unbeatable computer.
--@glyph X
--@color #00897B

local b, over, msg, wins = {}, false, "Your move (X)", { 0, 0, 0 }
local L = { {1,2,3},{4,5,6},{7,8,9},{1,4,7},{2,5,8},{3,6,9},{1,5,9},{3,5,7} }
local function winner(s) for _, l in ipairs(L) do local a = s[l[1]]; if a ~= 0 and a == s[l[2]] and a == s[l[3]] then return a end end
  for i = 1, 9 do if s[i] == 0 then return nil end end return 0 end
local function mm(s, turn)
  local w = winner(s); if w then return w == 2 and 1 or w == 1 and -1 or 0 end
  local best = turn == 2 and -2 or 2
  for i = 1, 9 do if s[i] == 0 then s[i] = turn; local v = mm(s, 3 - turn); s[i] = 0
    if turn == 2 then if v > best then best = v end else if v < best then best = v end end end end
  return best
end
local function reset() for i = 1, 9 do b[i] = 0 end over = false; msg = "Your move (X)" end
local function check() local w = winner(b)
  if w then over = true; if w == 1 then msg = "You win!"; wins[1] = wins[1] + 1 elseif w == 2 then msg = "Computer wins"; wins[2] = wins[2] + 1 else msg = "Draw"; wins[3] = wins[3] + 1 end end
  return over end
function init() reset(); app.fps(0) end
function draw()
  gfx.text(120, 18, msg, gfx.col.text, 2, 1)
  for i = 1, 9 do
    local x, y = 12 + ((i - 1) % 3) * 72, 40 + ((i - 1) // 3) * 72
    gfx.rrect(x, y, 68, 68, 10, gfx.col.surface)
    if b[i] == 1 then gfx.text(x + 34, y + 34, "X", gfx.col.accent, 4, 1) elseif b[i] == 2 then gfx.text(x + 34, y + 34, "O", gfx.col.warn, 4, 1) end
  end
  gfx.text(120, 266 - 22, "You " .. wins[1] .. "   CPU " .. wins[2] .. "   Draw " .. wins[3], gfx.col.dim, 1, 1)
  gfx.rrect(70, 250, 100, 24, 8, gfx.col.accent); gfx.text(120, 262, "New game", gfx.col.white, 1, 1)
end
function touch(p, x, y)
  if p ~= "up" then return end
  if y >= 248 then reset(); app.redraw(); return end
  if over then return end
  local c, r = (x - 12) // 72, (y - 40) // 72
  if c < 0 or c > 2 or r < 0 or r > 2 then return end
  local i = r * 3 + c + 1
  if b[i] ~= 0 then return end
  b[i] = 1
  if not check() then
    local bi, bv = nil, -2
    for k = 1, 9 do if b[k] == 0 then b[k] = 2; local v = mm(b, 1); b[k] = 0; if v > bv then bv, bi = v, k end end end
    b[bi] = 2; if not check() then msg = "Your move (X)" end
  end
  app.redraw()
end
