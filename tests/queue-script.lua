local t = require("termen")
local function reload(s, e)
    if e.cols == 99 and e.rows == 37 then s:send("R") end
end
local first = t.on("reload", reload)
for i = 2, 1024 do t.on("reload", reload) end
t.on("ready", reload)
assert(not pcall(t.on, "reload", reload))
t.off(first)
t.on("reload", reload)
t.timer.after(60000, function() end)
t.on("resize", function(_, e) t.set("scrollback.multiplier", e.cols + e.rows) end)
t.on("focus", function(s) s:send("A") end)
t.on("focus", function(s) s:send("B") end)
t.keymap.set("F8", function() t.session.current():send("K") end)
return {}
