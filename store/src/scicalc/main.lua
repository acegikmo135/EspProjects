--@id scicalc
--@name Scientific Calc
--@version 1.0.0
--@author ESP Mobile
--@desc Expression calculator: brackets, powers, sqrt, trig, log, pi.
--@glyph S
--@color #5D4037

local expr, res = "", ""
local keys = {
  { "sin(", "cos(", "tan(", "C", "<" }, { "sqrt(", "log(", "ln(", "(", ")" }, { "7", "8", "9", "/", "^" },
  { "4", "5", "6", "*", "pi" }, { "1", "2", "3", "-", "ans" }, { "0", ".", "e", "+", "=" } }
local last = 0
local env = { sin = math.sin, cos = math.cos, tan = math.tan, sqrt = math.sqrt, log = function(x) return math.log(x, 10) end, ln = math.log, pi = math.pi, e = 2.718281828 }
local function eval()
  if expr == "" then return end
  if expr:find("[^%w%.%+%-%*/%^%(%)%s]") then res = "Error"; return end
  local s = expr:gsub("(%d*%.?%d+)", function(n) if n:find("%.") then return n end return n .. ".0" end)
  env.ans = last
  local f = load("return " .. s, "e", "t", env)
  if not f then res = "Error"; return end
  local ok, v = pcall(f)
  if ok and type(v) == "number" and v == v then last = v; res = string.format("%.8g", v) else res = "Error" end
end
function init() app.fps(0) end
function draw()
  gfx.rrect(6, 6, 228, 76, 10, gfx.col.surface)
  local shown = #expr > 18 and expr:sub(-18) or expr
  gfx.text(228, 28, shown == "" and "0" or shown, gfx.col.dim, 2, 2)
  gfx.text(228, 62, res, gfx.col.text, 3, 2)
  for r, row in ipairs(keys) do for c, k in ipairs(row) do
    local x, y = 6 + (c - 1) * 46, 90 + (r - 1) * 30
    local col = k == "=" and gfx.col.accent or (k == "C" or k == "<") and gfx.col.bad or (k:match("^%d$") or k == ".") and gfx.col.surface or gfx.rgb(55, 71, 79)
    gfx.rrect(x, y, 43, 27, 8, col); gfx.text(x + 21, y + 13, (k:gsub("%($", "")), gfx.col.white, #k > 2 and 0 or 1, 1)
  end end
  gfx.text(120, 275 - 14, "Angles in radians", gfx.col.dim, 0, 1)
end
function touch(p, x, y)
  if p ~= "up" then return end
  local c, r = (x - 6) // 46 + 1, (y - 90) // 30 + 1
  local k = keys[r] and keys[r][c]; if not k then return end
  if k == "C" then expr, res = "", ""
  elseif k == "<" then expr = expr:sub(1, -2)
  elseif k == "=" then eval()
  elseif #expr < 60 then expr = expr .. k; res = "" end
  app.redraw()
end
