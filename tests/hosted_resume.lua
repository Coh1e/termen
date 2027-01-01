local t = require("termen")
t.on("ready", function(s)
    t.shared.set("challenge",42)
    local timer
    timer = t.timer.every(10, function()
        if t.shared.get("answer") ~= 43 then return end
        timer:stop()
        local ok = t.shared.get("old") == true and t.shared.get("peer\0数据").version == 1 and t.shared.get("seen") == 1
        t.shared.set("departed",4)
        s:send(ok and "exit 48\r" or "exit 78\r")
    end)
end)
return {}
