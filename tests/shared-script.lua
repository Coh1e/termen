local t = require("termen")
assert(isolated == nil)
isolated = true
t.set("main.shell", "pwsh.exe")
t.set("scrollback.multiplier", 2 + 3)
assert(not pcall(t.set, "main.font", "Wrong:size=nan"))
t.on("ready", function(s)
    local obj = {n=7, text="中文"}
    t.shared.set("__proto__", obj)
    t.shared.set("constructor", t.json.null)
    t.shared.set("a\0b", {false, "x\0y"})
    t.shared.set("peer", 17)
    obj.n = 10
    obj.self = obj
    for _, value in ipairs({obj, function() end, 0/0, math.huge}) do
        assert(not pcall(t.shared.set, "__proto__", value))
    end
    assert(not pcall(t.shared.set, "__proto__", nil))
    s:send("written")
end)
t.on("focus", function(s)
    local value = t.shared.get("__proto__")
    if value == nil then s:send("empty") return end
    assert(value.text == "中文" and t.shared.get("constructor") == t.json.null)
    assert(t.shared.get("a") == nil and t.shared.get("a\0b")[2] == "x\0y")
    value.n = 99
    t.set("scrollback.multiplier", t.shared.get("__proto__").n)
end)
t.on("blur", function() t.set("scrollback.multiplier", t.shared.get("counter")) end)
t.on("bell", function() error("peer") end)
return {}
