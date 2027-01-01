local t = require("termen")
local yes = false

local function draw()
    local buttons = yes and " No    \27[7m Yes \27[0m" or "\27[7m No \27[0m   Yes"
    t.tty.write("\27[2J\27[H\27[?25l  Continue?\r\n\r\n  " .. buttons)
end

t.tty.on_resize(draw)
t.tty.on_key(function(key)
    if key == "Escape" then return t.app.exit(130) end
    if key == "Enter" then
        t.stdout.write(yes and "yes\n" or "no\n")
        return t.app.exit(yes and 0 or 1)
    end
    if key == "Tab" then yes = not yes end
    if key == "Left" then yes = false end
    if key == "Right" then yes = true end
    draw()
end)
draw()
