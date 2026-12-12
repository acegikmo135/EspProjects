--@id reaction
--@name Reaction Test
--@version 1.0.0
--@author ESP Mobile
--@desc Tap as soon as the screen turns green. Best time is saved.
--@glyph R
--@color #43A047

local state, t0, wait, ms, best = "idle", 0, 0, 0, 0
function init() best = tonumber(fs.read("best") or "0") or 0; math.randomseed(time.ms()); app.fps(0) end
function draw()
  local bg = state == "wait" and gfx.rgb(198, 40, 40) or state == "go" and gfx.rgb(46, 160, 67) or gfx.rgb(30, 90, 160)
  gfx.fill(0, 0, gfx.W, gfx.H, bg)
  if led then if state == 'wait' then led.set(255, 0, 0) elseif state == 'go' then led.set(0, 255, 0) elseif state == 'early' then led.set(255, 0, 0) else led.off() end end
  local m = state == "idle" and "Tap to start" or state == "wait" and "Wait for green..." or state == "go" and "TAP NOW!" or state == "early" and "Too early!" or (ms .. " ms")
  gfx.text(120, 110, m, gfx.col.white, 3, 1)
  if state == "done" or state == "early" then gfx.text(120, 150, "Tap to retry", gfx.col.white, 1, 1) end
  if best > 0 then gfx.text(120, 250, "Best: " .. best .. " ms", gfx.col.white, 1, 1) end
end
function tick(d)
  if state == "wait" then wait = wait - d; if wait <= 0 then state = "go"; t0 = time.ms(); app.fps(60); app.redraw() end end
end
function touch(p)
  if p ~= "down" then return end
  if state == "idle" or state == "done" or state == "early" then state = "wait"; wait = math.random(1200, 4000); app.fps(20)
  elseif state == "wait" then state = "early"; app.fps(0)
  elseif state == "go" then
    ms = time.ms() - t0; state = "done"; app.fps(0)
    if best == 0 or ms < best then best = ms; fs.write("best", tostring(best)) end
  end
  app.redraw()
end
