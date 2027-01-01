local t = require("termen")
t.on("ready", function(s)
    local previous
    t.timer.every(20, function()
        local title = s:text("scrollback"):find("diagnostic") and "Pipe diagnostic" or "Pipe clean"
        if title ~= previous then t.set("main.title", title) previous = title end
    end)
end)
return t.module.load("./locked.lua")
