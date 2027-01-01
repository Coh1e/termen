local t = require("termen")
local request = assert(t.app.request(), "expected a confirmation request")
local yes, offset = false, 0
local title, lines, page, x, y, pressed

local function at(col, row)
    return ("\27[%d;%dH"):format(row + 1, col + 1)
end

local function draw()
    if not x then return end
    offset = math.max(0, math.min(offset, #lines - page))
    local parts = { "\27[?25l\27[2J\27[H\27[1;36m", table.concat(title, "\r\n"), "\27[0m" }
    for i = 1, math.min(page, #lines - offset) do
        parts[#parts + 1] = at(1, #title + i - 1) .. lines[offset + i]
    end
    if #lines > page then
        local hint = ("%d-%d/%d  PgUp/PgDn"):format(offset + 1, offset + page, #lines)
        parts[#parts + 1] = at(1, y - 1) .. t.text.truncate(hint, t.tty.size().cols - 2)
    end
    for i, label in ipairs { " No  ", " Yes " } do
        local selected = yes == (i == 2)
        parts[#parts + 1] = at(x + (i - 1) * 8, y) .. (selected and "\27[7m" or "") .. label .. "\27[0m"
    end
    t.tty.write(table.concat(parts))
end

local function layout()
    local size = t.tty.size()
    pressed, x = nil, nil
    local width = math.max(2, size.cols - 2)
    title = t.text.wrap(request.title, width)
    page = size.rows - #title - 2
    if size.cols < 14 or page < 1 then return t.tty.write("\27[2J\27[H\27[?25lEsc") end
    lines = t.text.wrap(request.preview, width)
    x, y = math.floor((size.cols - 13) / 2), size.rows - 1
    draw()
end

local function finish()
    t.stdout.write(yes and "yes\n" or "no\n")
    t.app.exit(yes and 0 or 1)
end

t.tty.on_resize(layout)
t.tty.on_key(function(key)
    if key == "Escape" then return t.app.exit(130) end
    if not x then return end
    if key == "Enter" then return finish() end
    if key == "Tab" then yes = not yes end
    if key == "Left" then yes = false end
    if key == "Right" then yes = true end
    local steps = { PageUp = -page, PageDown = page, Up = -1, Down = 1 }
    offset = offset + (steps[key] or 0)
    draw()
end)
t.tty.on_mouse(function(event)
    if not x then return end
    if event.type == "wheelUp" or event.type == "wheelDown" then
        offset = offset + (event.type == "wheelUp" and -3 or 3)
        return draw()
    end
    local dx, hit = event.x - x
    if event.y == y then
        if dx >= 0 and dx < 5 then hit = false end
        if dx >= 8 and dx < 13 then hit = true end
    end
    if event.type == "down" then pressed = hit end
    if event.type == "up" then
        if hit ~= nil and pressed == hit then yes = hit; return finish() end
        pressed = nil
    end
end)
layout()
