local t = require("termen")
local key = "peer\0数据"
if writer then
    t.keymap.set("F8", function()
        t.set("main.title", prefix .. "resumed-" .. t.shared.get(key).version)
    end)
    t.keymap.set("F7", function()
        while true do end
    end)
    t.keymap.set("F9", function()
        assert(not pcall(error, "recovered"))
        t.set("main.title", prefix .. "peer-" .. t.shared.get("departed"))
    end)
end
local function consume(version)
    local timer
    timer = t.timer.every(10, function()
        local data = t.shared.get(key)
        if not data or data.version ~= version then return end
        timer:stop()
        data.version = 0
        assert(t.shared.get(key).version == version)
        t.shared.set("seen", version)
        t.set("main.title", prefix .. version)
    end)
end
t.on("ready", function()
    if not writer then return consume(1) end
    t.shared.set(key, {version=1})
    t.shared.set("old", true)
    t.timer.every(10, function()
        if t.shared.get("challenge") == 42 and t.shared.get("answer") ~= 43 then t.shared.set("answer",43) end
        if t.shared.get("old") ~= true then t.set("main.title", "lost-on-failure") end
    end)
    local cycle = {}
    cycle.self = cycle
    assert(not pcall(t.shared.set, key, cycle))
end)
t.on("reload", function()
    assert(t.shared.get("old") == nil)
    if writer then t.shared.set(key, {version=2}) else consume(2) end
end)
return t.module.load("./" .. (writer and "a" or "b") .. "-settings.lua")
