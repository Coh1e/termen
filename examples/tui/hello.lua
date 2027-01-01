local t = require("termen")
local screen = t.ui.screen()

local function draw()
    screen:clear()
    screen:text(0, 0, "Hello Termen! 你好", { fg = "#60d5e8", bold = true })
    screen:text(0, 1, screen.cols .. " x " .. screen.rows .. "    Esc to exit")
    screen:present()
end

t.tty.on_resize(draw)
t.tty.on_key(function(key)
    if key == "Escape" then t.app.exit(0) end
end)
draw()
