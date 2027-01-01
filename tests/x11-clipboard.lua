local t = require("termen")
local phase = 0
t.on("bell", function(s)
    local step = phase
    phase = phase + 1
    if step == 0 then t.clipboard.set("中文 🦀\r\nsecond") end
    t.async.run(function()
        local value = t.clipboard.get()
        if value then
            s:send(step == 1 and value == "中文 🦀\r\nsecond" and "accepted" or "unexpected")
        else
            s:send(step == 1 and "unexpected" or "denied")
        end
    end)
end)
return t.module.load("./grid.lua")
