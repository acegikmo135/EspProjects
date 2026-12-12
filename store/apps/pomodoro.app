--@id pomodoro
--@name Pomodoro
--@version 1.0.0
--@author ESP Mobile
--@desc Focus timer: 25 min work, 5 min break, with a notification.
--@glyph P
--@color #E64A19

local FOCUS, BREAK = 25 * 60, 5 * 60
local mode, left, running, last, done = "focus", FOCUS, false, 0, 0
local function len() return mode == "focus" and FOCUS or BREAK end
function init() app.fps(0) end
function tick(ms)
  if not running then return end
  local now = time.ms(); local d = (now - last) / 1000; last = now
  left = left - d
  if left <= 0 then
    if mode == "focus" then done = done + 1; app.notify("Pomodoro", "Focus done! Take a break.") else app.notify("Pomodoro", "Break over. Back to focus.") end
    mode = mode == "focus" and "break" or "focus"; left = len(); running = false; app.fps(0)
  end
  app.redraw()
end
function draw()
  if led then if running then if mode == "focus" then led.set(255, 60, 0) else led.set(0, 200, 60) end else led.off() end end
  local col = mode == "focus" and gfx.rgb(230, 74, 25) or gfx.col.good
  gfx.text(120, 20, mode == "focus" and "FOCUS" or "BREAK", col, 2, 1)
  local frac = left / len()
  local cx, cy, r = 120, 110, 70
  gfx.circle(cx, cy, r, gfx.col.surface); gfx.circle(cx, cy, r - 1, gfx.col.surface)
  local n = math.floor(frac * 60)
  for i = 0, n do local a = -math.pi / 2 + i / 60 * 2 * math.pi; gfx.disc(cx + math.cos(a) * r, cy + math.sin(a) * r, 4, col) end
  local s = math.max(0, math.ceil(left))
  gfx.text(cx, cy, string.format("%02d:%02d", s // 60, s % 60), gfx.col.text, 4, 1)
  gfx.text(120, 205, "Completed: " .. done, gfx.col.dim, 1, 1)
  gfx.rrect(20, 226, 100, 36, 12, col); gfx.text(70, 244, running and "Pause" or "Start", gfx.col.white, 2, 1)
  gfx.rrect(130, 226, 90, 36, 12, gfx.col.surface); gfx.text(175, 244, "Reset", gfx.col.text, 1, 1)
  gfx.rrect(180, 6, 54, 24, 8, gfx.col.surface); gfx.text(207, 18, "Skip", gfx.col.dim, 1, 1)
end
function touch(p, x, y)
  if p ~= "up" then return end
  if y > 220 then
    if x < 125 then running = not running; last = time.ms(); app.fps(running and 2 or 0)
    else running = false; left = len(); app.fps(0) end
  elseif y < 34 and x > 176 then mode = mode == "focus" and "break" or "focus"; left = len(); running = false; app.fps(0) end
  app.redraw()
end
