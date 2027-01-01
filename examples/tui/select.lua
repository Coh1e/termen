local t = require("termen")
local input, items, index = {}, {}, 1

local function draw()
    local size = t.tty.size()
    local start = math.max(1, index - size.rows + 1)
    local rows = {}
    for i = start, math.min(#items, start + size.rows - 1) do
        local safe = items[i]:gsub("[%z\1-\31\127]", "?"):gsub("\194[\128-\159]", "?")
        local line = t.text.truncate(safe, size.cols)
        rows[#rows + 1] = i == index and "\27[7m" .. line .. "\27[0m" or line
    end
    t.tty.write("\27[?25l\27[2J\27[H" .. table.concat(rows, "\r\n"))
end

t.stdin.on_data(function(chunk) input[#input + 1] = chunk end)
t.stdin.on_end(function()
    for line in table.concat(input):gmatch("[^\r\n]+") do items[#items + 1] = line end
    input = nil
    if #items == 0 then return t.app.exit(1) end
    draw()
end)
t.tty.on_resize(draw)
t.tty.on_key(function(key)
    if key == "Escape" then return t.app.exit(130) end
    if #items == 0 then return end
    if key == "Up" then index = math.max(1, index - 1) end
    if key == "Down" then index = math.min(#items, index + 1) end
    if key == "Enter" then
        t.stdout.write(items[index] .. "\n")
        return t.app.exit(0)
    end
    draw()
end)
