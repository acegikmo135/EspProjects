--@id nettools
--@name Net Tools
--@version 1.0.0
--@author ESP Mobile
--@desc Show IP addresses, find your public IP and test connection latency.
--@glyph N
--@color #0277BD

local lines = {}
local function log(s) lines[#lines + 1] = s; if #lines > 12 then table.remove(lines, 1) end end
function init() log("Local IP: " .. (net.connected() and net.ip() or "not connected")); app.fps(0) end
local function btn(x, y, w, t, c) gfx.rrect(x, y, w, 28, 10, c); gfx.text(x + w // 2, y + 14, t, gfx.col.white, 1, 1) end
function draw()
  gfx.rrect(6, 6, 228, 190, 10, gfx.col.surface)
  for i, l in ipairs(lines) do gfx.text(14, 18 + (i - 1) * 15, l:sub(1, 34), gfx.col.text, 0, 0) end
  btn(6, 204, 110, "Public IP", gfx.col.accent); btn(124, 204, 110, "Latency", gfx.col.good)
  btn(6, 240, 110, "Clear", gfx.col.surface); btn(124, 240, 110, "Refresh IP", gfx.col.warn)
end
function touch(p, x, y)
  if p ~= "up" or y < 200 then return end
  local left = x < 120
  if y < 236 then
    if not net.connected() then log("Wi-Fi not connected"); app.redraw(); return end
    if left then
      log("Asking for public IP..."); app.redraw()
      local b, c = net.get("https://api.ipify.org"); if b then log("Public IP: " .. b:sub(1, 40)) else log("Failed: " .. tostring(c)) end
    else
      local t0 = time.ms(); local b, c = net.get("https://www.google.com/generate_204"); local dt = time.ms() - t0
      if b then log("HTTPS RTT: " .. dt .. " ms (status " .. tostring(c) .. ")") else log("Failed: " .. tostring(c)) end
    end
  elseif left then lines = {}
  else log("Local IP: " .. (net.connected() and net.ip() or "not connected")) end
  app.redraw()
end
