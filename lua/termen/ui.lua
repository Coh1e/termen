local t = ...
local ui = {}
local Screen = {}
Screen.__index = Screen

local function color(value, channel)
    if not value then return "" end
    local r, g, b = value:match("^#(%x%x)(%x%x)(%x%x)$")
    assert(r, "expected #RRGGBB")
    return (";%d;2;%d;%d;%d"):format(channel, tonumber(r, 16), tonumber(g, 16), tonumber(b, 16))
end

local function style(s)
    if not s then return "\27[0m" end
    return "\27[0" .. (s.bold and ";1" or "") .. (s.reverse and ";7" or "")
        .. color(s.fg, 38) .. color(s.bg, 48) .. "m"
end

local function safe(text)
    return (text:gsub("[%z\1-\31\127]", "?"):gsub("\194[\128-\159]", "?"))
end

function ui.screen()
    local screen = setmetatable({}, Screen)
    screen:clear()
    return screen
end

function Screen:clear()
    local size = t.tty.size()
    if self.cols ~= size.cols or self.rows ~= size.rows then self.previous = nil end
    self.cols, self.rows, self.lines = size.cols, size.rows, {}
end

function Screen:text(x, y, text, attributes, limit)
    assert(x % 1 == 0 and y % 1 == 0, "expected integer coordinates")
    if y < 0 or y >= self.rows or x >= self.cols then return end
    local width = math.min(self.cols - x, limit or (self.cols - x))
    local skip = math.max(0, -x)
    if width <= skip then return end
    text = t.text.slice_cells(safe(text), skip, width - skip)
    if text == "" then return end
    local line = self.lines[y] or {}
    line[#line + 1] = ("\27[%d;%dH"):format(y + 1, math.max(0, x) + 1) .. style(attributes) .. text
    self.lines[y] = line
end

function Screen:present()
    local before = self.previous or {}
    local frame, output = {}, {}
    if not self.previous then output[1] = "\27[?25l\27[0m\27[2J" end
    for y = 0, self.rows - 1 do
        local line = self.lines[y] and table.concat(self.lines[y]) or ""
        frame[y] = line
        if line ~= (before[y] or "") then
            output[#output + 1] = ("\27[%d;1H\27[0m\27[2K"):format(y + 1) .. line
        end
    end
    if #output > 0 then t.tty.write(table.concat(output) .. "\27[0m") end
    self.previous = frame
end

local interactive = { input = true, button = true, checkbox = true, list = true,
    menu = true, select = true, scroll = true }
local containers = { row = true, column = true, stack = true, border = true, dialog = true }
local lists = { list = true, menu = true, select = true }

for _, kind in ipairs { "row", "column", "stack", "label", "text", "border", "input",
    "button", "checkbox", "list", "menu", "select", "scroll", "dialog", "status", "progress" } do
    ui[kind] = function(props)
        local node = type(props) == "string" and { text = props } or props or {}
        node.kind = kind
        node.index = node.index or 1
        node.offset = node.offset or 0
        return node
    end
end

local function clamp(value, low, high)
    return math.max(low, math.min(high, value))
end

local function paint(screen, node, x, y, width, height, state)
    if width <= 0 or height <= 0 then return end
    local kind = node.kind
    if kind == "dialog" then
        local w, h = math.min(width, node.width or 40), math.min(height, node.height or 9)
        x, y = x + math.floor((width - w) / 2), y + math.floor((height - h) / 2)
        width, height = w, h
        for i = 0, height - 1 do screen:text(x, y + i, (" "):rep(width)) end
    end
    node.bounds = { x = x, y = y, w = width, h = height }
    if interactive[kind] then state.targets[#state.targets + 1] = node end
    local function line(row, text, attrs)
        if row < height then screen:text(x, y + row, text, attrs or node.style, width) end
    end
    if kind == "border" or kind == "dialog" then
        if width < 2 or height < 2 then return end
        line(0, "┌" .. ("─"):rep(width - 2) .. "┐")
        line(height - 1, "└" .. ("─"):rep(width - 2) .. "┘")
        for i = 1, height - 2 do
            line(i, "│")
            screen:text(x + width - 1, y + i, "│", node.style)
        end
        if node.title then screen:text(x + 1, y, node.title, node.style, width - 2) end
        if node[1] then paint(screen, node[1], x + 1, y + 1, width - 2, height - 2, state) end
    elseif containers[kind] then
        local row = kind == "row"
        local axis = row and "width" or "height"
        local space, free = row and width or height, 0
        for _, child in ipairs(node) do
            if child[axis] then space = space - child[axis] else free = free + 1 end
        end
        local used = 0
        for _, child in ipairs(node) do
            if kind == "stack" then
                paint(screen, child, x, y, width, height, state)
            else
                local n = child[axis]
                if not n then
                    n = math.floor(math.max(0, space) / free)
                    space, free = space - n, free - 1
                end
                n = clamp(n, 0, (row and width or height) - used)
                if row then paint(screen, child, x + used, y, n, height, state)
                else paint(screen, child, x, y + used, width, n, state) end
                used = used + n
            end
        end
    elseif lists[kind] then
        local items = node.items or {}
        node.index = clamp(node.index, 1, #items)
        node.offset = clamp(node.offset, math.max(0, node.index - height), node.index - 1)
        for i = 1, math.min(height, #items - node.offset) do
            local index = node.offset + i
            line(i - 1, tostring(items[index]), index == node.index and { reverse = true } or node.style)
        end
    elseif kind == "text" or kind == "scroll" then
        local rows = t.text.wrap(node.text or "", width)
        node.offset = clamp(node.offset, 0, #rows - height)
        for i = 1, math.min(height, #rows - node.offset) do line(i - 1, rows[node.offset + i]) end
    else
        local text = node.text or ""
        if kind == "button" then text = "[ " .. text .. " ]"
        elseif kind == "input" then text = (node.value or "") .. (node == state.focus and "_" or "")
        elseif kind == "checkbox" then text = (node.checked and "[x] " or "[ ] ") .. text
        elseif kind == "progress" then
            local cells = math.floor(clamp(node.value or 0, 0, 1) * width)
            text = ("█"):rep(cells) .. ("░"):rep(width - cells)
        end
        line(0, text, node == state.focus and { reverse = true } or node.style)
    end
end

function ui.run(root)
    local screen, state = ui.screen(), { targets = {} }
    local function draw()
        screen:clear()
        state.targets = {}
        local function layout() paint(screen, root, 0, 0, screen.cols, screen.rows, state) end
        layout()
        if state.focus then
            local visible = false
            for _, node in ipairs(state.targets) do
                if node == state.focus then visible = true end
            end
            if not visible then state.focus = nil end
        end
        if not state.focus and state.targets[1] then
            state.focus = state.targets[1]
            state.targets = {}
            screen:clear()
            layout()
        end
        screen:present()
    end
    local function keypress(key)
        local node = state.focus
        if root.on_key and root.on_key(key) then return draw() end
        if key == "Escape" then return t.app.exit(130) end
        if not node then return end
        local kind = node.kind
        if key == "Tab" then
            for i, child in ipairs(state.targets) do
                if child == node then state.focus = state.targets[i % #state.targets + 1]; break end
            end
        elseif lists[kind] or kind == "scroll" then
            local steps = { Up = -1, Down = 1, PageUp = -node.bounds.h, PageDown = node.bounds.h }
            if kind == "scroll" then node.offset = node.offset + (steps[key] or 0)
            elseif key == "Enter" and node.on_select and node.items and node.items[node.index] ~= nil then
                node.on_select(node.items[node.index], node.index)
            else node.index = node.index + (steps[key] or 0) end
        elseif kind == "checkbox" and (key == "Enter" or key == " ") then
            node.checked = not node.checked
            if node.on_change then node.on_change(node.checked) end
        elseif kind == "button" and key == "Enter" and node.on_press then node.on_press()
        elseif kind == "input" then
            local value = node.value or ""
            if key == "Backspace" then value = value:gsub("[^\128-\191][\128-\191]*$", "")
            elseif key == "Enter" and node.on_submit then node.on_submit(value)
            elseif key:match("^[^\128-\191][\128-\191]*$") and key:byte() >= 32 then value = value .. key end
            node.value = value
            if node.on_change then node.on_change(value) end
        end
        draw()
    end
    t.tty.on_resize(draw)
    t.tty.on_key(keypress)
    t.tty.on_mouse(function(event)
        for i = #state.targets, 1, -1 do
            local node = state.targets[i]
            local b = node.bounds
            if event.x >= b.x and event.x < b.x + b.w and event.y >= b.y and event.y < b.y + b.h then
                state.focus = node
                if event.type == "wheelUp" then return keypress("Up") end
                if event.type == "wheelDown" then return keypress("Down") end
                if event.type == "down" then
                    if lists[node.kind] then node.index = node.offset + event.y - b.y + 1 end
                    state.pressed = node
                elseif event.type == "up" and state.pressed == node then
                    state.pressed = nil
                    if node.kind ~= "input" then return keypress("Enter") end
                end
                break
            end
        end
        if event.type == "up" then state.pressed = nil end
        draw()
    end)
    draw()
    return draw
end

return ui
