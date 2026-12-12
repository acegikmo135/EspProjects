--@id tictactoe
--@name Tic-Tac-Toe
--@version 1.1.0
--@author ESP Mobile
--@desc Play against the robot (easy or unbeatable) or against a friend on the same screen.
--@glyph X
--@color #00897B

local b, over, turn, msg = {}, false, 1, ""
local mode = nil            -- nil = menu, "hard", "easy", "two"
local wins = { 0, 0, 0 }
local L = { {1,2,3},{4,5,6},{7,8,9},{1,4,7},{2,5,8},{3,6,9},{1,5,9},{3,5,7} }

local function winner(s)
  for _, l in ipairs(L) do local a = s[l[1]]; if a ~= 0 and a == s[l[2]] and a == s[l[3]] then return a end end
  for i = 1, 9 do if s[i] == 0 then return nil end end
  return 0
end

-- alpha-beta minimax, score from the robot's (O = 2) point of view; prefers quicker wins
local function ab(s, t, a, bt, d)
  local w = winner(s)
  if w == 2 then return 10 - d elseif w == 1 then return d - 10 elseif w == 0 then return 0 end
  if t == 2 then
    local best = -100
    for i = 1, 9 do if s[i] == 0 then s[i] = 2; local v = ab(s, 1, a, bt, d + 1); s[i] = 0
      if v > best then best = v end; if best > a then a = best end; if a >= bt then break end end end
    return best
  else
    local best = 100
    for i = 1, 9 do if s[i] == 0 then s[i] = 1; local v = ab(s, 2, a, bt, d + 1); s[i] = 0
      if v < best then best = v end; if best < bt then bt = best end; if a >= bt then break end end end
    return best
  end
end

local function robotMove()
  local free, n = {}, 0
  for i = 1, 9 do if b[i] == 0 then free[#free + 1] = i else n = n + 1 end end
  if mode == "easy" then return free[math.random(1, #free)] end
  if n <= 1 then                                   -- opening book: centre, else a corner
    if b[5] == 0 then return 5 end
    return ({ 1, 3, 7, 9 })[math.random(1, 4)]
  end
  local bi, bv = free[1], -100
  for _, i in ipairs(free) do b[i] = 2; local v = ab(b, 1, -100, 100, 1); b[i] = 0; if v > bv then bv, bi = v, i end end
  return bi
end

local function reset()
  for i = 1, 9 do b[i] = 0 end
  over = false; turn = 1
  msg = mode == "two" and "X's turn" or "Your move (X)"
end

local function check()
  local w = winner(b)
  if not w then return false end
  over = true
  if w == 0 then msg = "Draw"; wins[3] = wins[3] + 1
  elseif mode == "two" then msg = (w == 1 and "X" or "O") .. " wins!"; wins[w] = wins[w] + 1
  elseif w == 1 then msg = "You win!"; wins[1] = wins[1] + 1
  else msg = "Robot wins"; wins[2] = wins[2] + 1 end
  return true
end

function init() math.randomseed(time.ms()); app.fps(0) end

local function btn(x, y, w, h, t, c) gfx.rrect(x, y, w, h, 12, c); gfx.text(x + w // 2, y + h // 2, t, gfx.col.white, 2, 1) end

function draw()
  if not mode then
    gfx.text(120, 40, "Tic-Tac-Toe", gfx.col.text, 3, 1)
    gfx.text(120, 70, "Choose a mode", gfx.col.dim, 1, 1)
    btn(30, 100, 180, 44, "Robot - Hard", gfx.col.accent)
    btn(30, 154, 180, 44, "Robot - Easy", gfx.col.good)
    btn(30, 208, 180, 44, "2 Players", gfx.col.warn)
    return
  end
  gfx.text(120, 18, msg, gfx.col.text, 2, 1)
  for i = 1, 9 do
    local x, y = 12 + ((i - 1) % 3) * 72, 40 + ((i - 1) // 3) * 72
    gfx.rrect(x, y, 68, 68, 10, gfx.col.surface)
    if b[i] == 1 then gfx.text(x + 34, y + 34, "X", gfx.col.accent, 4, 1) elseif b[i] == 2 then gfx.text(x + 34, y + 34, "O", gfx.col.warn, 4, 1) end
  end
  local n1, n2 = mode == "two" and "X" or "You", mode == "two" and "O" or "Bot"
  gfx.text(120, 258 - 14, n1 .. " " .. wins[1] .. "   " .. n2 .. " " .. wins[2] .. "   Draw " .. wins[3], gfx.col.dim, 1, 1)
  gfx.rrect(10, 250, 105, 24, 8, gfx.col.accent); gfx.text(62, 262, "New game", gfx.col.white, 1, 1)
  gfx.rrect(125, 250, 105, 24, 8, gfx.col.surface); gfx.text(177, 262, "Change mode", gfx.col.text, 1, 1)
end

function touch(p, x, y)
  if p ~= "up" then return end
  if not mode then
    local m = y >= 100 and y < 144 and "hard" or y >= 154 and y < 198 and "easy" or y >= 208 and y < 252 and "two" or nil
    if m and x >= 30 and x < 210 then mode = m; wins = { 0, 0, 0 }; reset(); app.redraw() end
    return
  end
  if y >= 248 then
    if x < 120 then reset() else mode = nil end
    app.redraw(); return
  end
  if over then return end
  local c, r = (x - 12) // 72, (y - 40) // 72
  if c < 0 or c > 2 or r < 0 or r > 2 then return end
  local i = r * 3 + c + 1
  if b[i] ~= 0 then return end
  if mode == "two" then
    b[i] = turn
    if not check() then turn = 3 - turn; msg = (turn == 1 and "X" or "O") .. "'s turn" end
  else
    b[i] = 1
    if not check() then
      b[robotMove()] = 2
      if not check() then msg = "Your move (X)" end
    end
  end
  app.redraw()
end
