local t = require("termen")
t.on("ready", function()
    t.set("key-bindings.regex-copy", {"[first] F3", "[missing] F4"})
end)
return {
    ["regex:first"] = { regex = "id([0-9]+)" },
    ["regex:second"] = { regex = "name([a-z]+)" },
    key_bindings = { regex_copy = {"[first] F1", "[second] F2"} },
}
