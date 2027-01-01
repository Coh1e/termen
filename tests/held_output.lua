local t = require("termen")
local function check(s, prefix)
    if s:text():find("retained-output",1,true) then t.set("main.title",prefix .. "output") end
end
t.on("ready", function(s)
    local timer
    timer = t.timer.every(20, function()
        if not s:text():find("retained-output",1,true) then return end
        timer:stop()
        t.timer.after(200,function() check(s,"held-") end)
    end)
end)
t.keymap.set("F8", function(s) check(s,"interactive-") end)
return {}
