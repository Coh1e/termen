local t = require("termen")
local function paint()
    t.tty.write("\27[?25l\27[2J\27[H\27P7;1q#15!4~$#3@")
    t.tty.write("\27\\")
end
t.tty.on_resize(paint)
paint()
t.timer.after(1200, function() t.app.exit(0) end)
