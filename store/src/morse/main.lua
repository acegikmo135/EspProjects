--@id morse
--@name Morse Code
--@version 1.0.0
--@author ESP Mobile
--@desc Type text, see its Morse code and play it as a flashing signal.
--@glyph M
--@color #FF6F00

local code = { a=".-",b="-...",c="-.-.",d="-..",e=".",f="..-.",g="--.",h="....",i="..",j=".---",k="-.-",l=".-..",m="--",n="-.",o="---",p=".--.",q="--.-",r=".-.",s="...",t="-",u="..-",v="...-",w=".--",x="-..-",y="-.--",z="--..",
  ["0"]="-----",["1"]=".----",["2"]="..---",["3"]="...--",["4"]="....-",["5"]=".....",["6"]="-....",["7"]="--...",["8"]="---..",["9"]="----." }
local text, morse, seq, pos, t, lit = "SOS", "", {}, 0, 0, false
local function build()
  local m, s = {}, {}
  for ch in text:lower():gmatch(".") do
    if ch == " " then m[#m + 1] = "/"; s[#s + 1] = { false, 6 }
    elseif code[ch] then m[#m + 1] = code[ch]
      for d in code[ch]:gmatch(".") do s[#s + 1] = { true, d == "." and 1 or 3 }; s[#s + 1] = { false, 1 } end
      s[#s + 1] = { false, 2 } end
  end
  morse = table.concat(m, " "); seq = s; pos = 0
end
function init() build(); app.fps(0) end
function tick(ms)
  t = t - ms
  if t <= 0 then pos = pos + 1
    if pos > #seq then lit = false; app.fps(0); pos = 0 else lit = seq[pos][1]; t = seq[pos][2] * 150 end
    if led then if lit then led.set(255, 160, 0) else led.off() end end
    app.redraw() end
end
function draw()
  gfx.text(14, 16, "Text", gfx.col.dim, 1, 0)
  gfx.rrect(6, 26, 228, 34, 8, gfx.col.surface); gfx.text(14, 43, text:sub(1, 22), gfx.col.text, 2, 0)
  gfx.text(14, 76, "Morse", gfx.col.dim, 1, 0)
  gfx.rrect(6, 86, 228, 90, 8, gfx.col.surface)
  for i = 0, 3 do gfx.text(12, 100 + i * 20, morse:sub(i * 26 + 1, i * 26 + 26), gfx.col.warn, 1, 0) end
  gfx.rrect(90, 186, 60, 60, 30, lit and gfx.col.warn or gfx.col.surface); gfx.circle(120, 216, 30, gfx.col.dim)
  gfx.rrect(6, 250, 108, 24, 8, gfx.col.accent); gfx.text(60, 262, "Edit text", gfx.col.white, 1, 1)
  gfx.rrect(124, 250, 108, 24, 8, gfx.col.good); gfx.text(178, 262, pos > 0 and "Stop" or "Play", gfx.col.white, 1, 1)
end
function touch(p, x, y)
  if p ~= "up" or y < 246 then return end
  if x < 120 then app.input("Message", text, function(s) text = s:sub(1, 40); build(); app.redraw() end)
  elseif pos > 0 then pos = 0; lit = false; app.fps(0); if led then led.off() end
  else pos = 0; t = 0; app.fps(30) end
  app.redraw()
end
