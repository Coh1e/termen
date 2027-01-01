local t = require("termen")
t.on("ready", function(s)
    for _, args in ipairs({{}, {42}, {"a\0b"}, {"x","y"}, {string.rep("x",65537)}}) do
        assert(not pcall(t.clipboard.set, unpack(args)))
    end
    t.clipboard.set("")
    t.async.run(function()
        t.clipboard.set("脚本 🦀")
        assert(not t.clipboard.get(1))
        assert(t.clipboard.get() == "中文 🦀\r\nsecond")
        s:send("written")
        local text, err = t.clipboard.get()
        if not text and err then s:send("focus") end
    end)
    s:send("written")
end)
t.on("blur", function(s)
    if not pcall(t.clipboard.set, "denied") then s:send("focus") end
end)
return {}
