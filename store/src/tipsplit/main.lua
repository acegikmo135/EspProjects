--@id tipsplit
--@name Tip & Split
--@version 1.0.0
--@author ESP Mobile
--@desc Bill splitter with tip percentage and per-person totals.
--@glyph $
--@color #2E7D32

local str, tip, ppl = "0", 15, 2
function init() app.fps(0) end
local function money(v) v = math.floor(v * 100 + 0.5); return string.format("%d.%02d", v // 100, v % 100) end
function draw()
  local bill = tonumber(str) or 0
  local tipAmt = bill * tip / 100
  local total = bill + tipAmt
  gfx.text(10, 14, "Bill", gfx.col.dim, 1, 0)
  gfx.rrect(6, 24, 228, 36, 8, gfx.col.surface); gfx.text(14, 42, str, gfx.col.text, 3, 0)
  gfx.text(10, 74, "Tip " .. tip .. "%", gfx.col.text, 1, 0)
  for i, v in ipairs({ -5, -1, 1, 5 }) do gfx.rrect(80 + (i - 1) * 40, 62, 36, 24, 8, gfx.col.surface); gfx.text(98 + (i - 1) * 40, 74, (v > 0 and "+" or "") .. v, gfx.col.text, 1, 1) end
  gfx.text(10, 100, "People " .. ppl, gfx.col.text, 1, 0)
  gfx.rrect(120, 88, 50, 24, 8, gfx.col.surface); gfx.text(145, 100, "-", gfx.col.text, 2, 1)
  gfx.rrect(180, 88, 50, 24, 8, gfx.col.surface); gfx.text(205, 100, "+", gfx.col.text, 2, 1)
  gfx.rrect(6, 118, 228, 54, 10, gfx.col.surface)
  gfx.text(14, 132, "Tip " .. money(tipAmt) .. "   Total " .. money(total), gfx.col.dim, 1, 0)
  gfx.text(14, 156, "Each: " .. money(total / ppl), gfx.col.good, 3, 0)
  local keys = { "7", "8", "9", "4", "5", "6", "1", "2", "3", ".", "0", "<" }
  for i, k in ipairs(keys) do local x, y = 6 + ((i - 1) % 3) * 78, 178 + ((i - 1) // 3) * 24
    gfx.rrect(x, y, 74, 21, 6, gfx.col.surface); gfx.text(x + 37, y + 10, k, gfx.col.text, 1, 1) end
end
function touch(p, x, y)
  if p ~= "up" then return end
  if y >= 62 and y < 86 and x >= 80 then local i = (x - 80) // 40 + 1; local v = ({ -5, -1, 1, 5 })[i]; if v then tip = math.max(0, math.min(100, tip + v)) end
  elseif y >= 88 and y < 112 and x >= 120 then if x < 175 then ppl = math.max(1, ppl - 1) else ppl = math.min(50, ppl + 1) end
  elseif y >= 178 then
    local k = ({ "7","8","9","4","5","6","1","2","3",".","0","<" })[((y - 178) // 24) * 3 + x // 78 + 1]
    if k == "<" then str = #str > 1 and str:sub(1, -2) or "0"
    elseif k == "." then if not str:find("%.") then str = str .. "." end
    elseif k and #str < 8 then str = (str == "0") and k or (str .. k) end
  end
  app.redraw()
end
