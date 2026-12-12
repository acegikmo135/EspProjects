--@id worldclock
--@name World Clock
--@version 1.0.0
--@author ESP Mobile
--@desc Current time in 10 cities (standard time offsets, no DST).
--@glyph W
--@color #1565C0

local cities = {
  { "UTC", 0 }, { "London", 0 }, { "Paris", 1 }, { "Dubai", 4 }, { "Mumbai", 5.5 }, { "Singapore", 8 },
  { "Tokyo", 9 }, { "Sydney", 10 }, { "New York", -5 }, { "Los Angeles", -8 } }
local days = { "Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed" }
function init() app.fps(1) end
function tick() app.redraw() end
function draw()
  gfx.text(120, 14, time.valid() and "World Clock" or "Clock not set - connect Wi-Fi", time.valid() and gfx.col.text or gfx.col.warn, 1, 1)
  local now = time.now()
  for i, c in ipairs(cities) do
    local y = 28 + (i - 1) * 24
    local t = now + math.floor(c[2] * 3600)
    local sod = t % 86400; local h, m = sod // 3600, (sod % 3600) // 60
    local d = days[(t // 86400) % 7 + 1]
    local day = h >= 6 and h < 18
    gfx.rrect(6, y, 228, 22, 6, gfx.col.surface)
    gfx.disc(18, y + 11, 5, day and gfx.col.warn or gfx.col.dim)
    gfx.text(32, y + 11, c[1], gfx.col.text, 1, 0)
    gfx.text(160, y + 11, d, gfx.col.dim, 0, 1)
    gfx.text(228, y + 11, string.format("%02d:%02d", h, m), gfx.col.text, 2, 2)
  end
end
