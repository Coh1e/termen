local t = require("termen")
t.on("ready", function()
    for _, key in ipairs({"regex:new.regex", "regex:keep.regex", "regex:other.unknown"}) do
        assert(not pcall(t.set, key, "["))
    end
    t.set("main.title", "valid")
end)
return { ["regex:keep"] = { regex = "item([0-9]+)" } }
