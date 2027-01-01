local t = require("termen")
local function rejects(fn, ...)
    assert(not pcall(fn, ...), "invalid input accepted")
end
local function noop() end
local function multiplier(value) t.set("scrollback.multiplier", value) end
local invalid = string.char(237, 160, 128)
t.on("blur", function() error("expected") end)
for _, name in ipairs({"", "a b", "a\0b", "bad" .. invalid, false}) do
    rejects(t.command.create, name, noop)
end
rejects(t.command.create, "bad", 1)
rejects(t.command.execute, "unknown")
local id
id = t.command.create("test.增加", function(obj, n)
    t.off(id)
    t.command.create("test.增加", function() return 19 end)
    return obj.value + n
end)
rejects(t.command.create, "test.增加", noop)
t.command.create("fail", function() error("command failed") end)
t.keymap.set("F8", function()
    rejects(t.command.execute, "fail")
    multiplier(t.command.execute("test.增加", {value=5}, 2))
end)
for _, key in ipairs({"f8", "Alt+F4", "bad", "F8 F9", "F9\0", "Control+Control+J"}) do
    rejects(t.keymap.set, key, noop)
end
rejects(t.keymap.set, "F7", nil)
t.keymap.set("ISO_Left_Tab", noop)
rejects(t.keymap.set, "Shift+Tab", noop)
local paste
paste = t.keymap.set("Shift+Control+v", function()
    t.off(paste)
    multiplier(10)
    t.keymap.set("F9", function() multiplier(11) end)
end)
t.set("key-bindings.clipboard-paste", "none")
t.keymap.set("Shift+Insert", function() t.set("main.selection-target", "none") end)
for _, name in ipairs({"text-bindings." .. invalid, "environment.bad" .. invalid}) do
    rejects(t.set, name, "F7")
end
t.set("text-bindings.\\xed\\xa0\\x80\\x00", "F6")
t.set("text-bindings.🚀", "F5")
t.set("text-bindings.hello", "F7")
t.keymap.set("F10", function()
    t.set("text-bindings.hello", "none")
    t.set("text-bindings.other", "F10")
end)
t.keymap.set("F11", function() t.set("key-bindings.quit", "F11") end)
local resize, skip
resize = t.on("resize", function()
    t.off(resize)
    t.off(skip)
    multiplier(400)
    error("expected listener error")
end)
skip = t.on("resize", function(s) s:send("unexpected") end)
t.on("resize", function(_, e) multiplier(e.cols + e.rows) end)
t.on("focus", function()
    rejects(t.keymap.set, "Control+Shift+c", noop)
    rejects(t.keymap.set, "F7", noop)
    multiplier(23)
end)
return { selection_target = "primary" }
