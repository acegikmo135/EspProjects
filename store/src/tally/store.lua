-- storage helper module (loaded with require "store")
local M = {}
function M.load()
  local t = { { name = "Counter 1", n = 0 }, { name = "Counter 2", n = 0 }, { name = "Counter 3", n = 0 }, { name = "Counter 4", n = 0 } }
  local s = fs.read("tally.txt")
  if s then
    local i = 1
    for name, n in s:gmatch("([^\t\n]*)\t(%-?%d+)\n") do
      if t[i] then t[i].name, t[i].n = name, tonumber(n) end
      i = i + 1
    end
  end
  return t
end
function M.save(t)
  local out = {}
  for _, c in ipairs(t) do out[#out + 1] = c.name .. "\t" .. c.n .. "\n" end
  fs.write("tally.txt", table.concat(out))
end
return M
