local t = require("termen")
local pressed
t.tty.on_mouse(function(event)
    if event.type == "down" then pressed = event end
    if event.type == "up" and pressed and pressed.x == event.x and pressed.y == event.y then
        t.app.exit(event.x == 3 and event.y == 2 and 42 or 1)
    end
end)
