--@id decide
--@name Decide
--@version 1.0.0
--@author ESP Mobile
--@desc Magic 8-ball, coin flip and random number picker.
--@glyph ?
--@color #512DA8

local tab, ans, coin, lo, hi, num, anim = 1, "Ask a question, then tap", "Heads", 1, 6, 0, 0
local replies = { "Yes", "No", "Definitely", "Not likely", "Ask again", "Probably", "Absolutely not", "Looks good", "Cannot say", "Without doubt", "Doubtful", "Go for it" }
function init() math.randomseed(time.ms() + time.now()); app.fps(0) end
function tick(ms)
  anim = anim - 1
  if tab == 2 then coin = math.random(1, 2) == 1 and "Heads" or "Tails" end
  if tab == 3 then num = math.random(lo, hi) end
  if tab == 1 then ans = replies[math.random(1, #replies)] end
  if anim <= 0 then app.fps(0) end
  app.redraw()
end
function draw()
  local names = { "8-Ball", "Coin", "Number" }
  for i = 1, 3 do gfx.rrect((i - 1) * 78 + 4, 4, 74, 28, 10, i == tab and gfx.col.accent or gfx.col.surface); gfx.text((i - 1) * 78 + 41, 18, names[i], gfx.col.white, 1, 1) end
  if tab == 1 then
    gfx.disc(120, 130, 80, gfx.col.black); gfx.disc(120, 110, 32, gfx.rgb(40, 40, 120))
    gfx.text(120, 110, "8", gfx.col.white, 4, 1); gfx.text(120, 190, ans, gfx.col.accent, 2, 1)
  elseif tab == 2 then
    local h = coin == "Heads"
    gfx.disc(120, 120, 70, h and gfx.rgb(255, 193, 7) or gfx.rgb(176, 190, 197))
    gfx.circle(120, 120, 60, gfx.col.black); gfx.text(120, 120, h and "H" or "T", gfx.col.black, 4, 1)
    gfx.text(120, 210, coin, gfx.col.text, 3, 1)
  else
    gfx.text(120, 100, tostring(num), gfx.col.text, 4, 1)
    gfx.text(120, 150, "from " .. lo .. " to " .. hi, gfx.col.dim, 1, 1)
    for i, d in ipairs({ -10, -1, 1, 10 }) do gfx.rrect(12 + (i - 1) * 56, 170, 52, 28, 8, gfx.col.surface); gfx.text(38 + (i - 1) * 56, 184, (d > 0 and "+" or "") .. d .. " max", gfx.col.text, 0, 1) end
  end
  gfx.rrect(40, 236, 160, 34, 12, gfx.col.good); gfx.text(120, 253, "Tap here to " .. (tab == 1 and "ask" or tab == 2 and "flip" or "pick"), gfx.col.white, 1, 1)
end
function touch(p, x, y)
  if p ~= "up" then return end
  if y < 34 then tab = x // 78 + 1; if tab > 3 then tab = 3 end
  elseif tab == 3 and y >= 168 and y < 200 then local d = ({ -10, -1, 1, 10 })[(x - 12) // 56 + 1]; if d then hi = math.max(2, math.min(1000, hi + d)); lo = 1; num = math.min(num, hi) end
  elseif y >= 230 then anim = 10; app.fps(15) end
  app.redraw()
end
