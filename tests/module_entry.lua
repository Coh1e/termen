local t = require("termen")
local meta = t.module.entry
local n = require("theme")
assert(t.module.load("./value.lua") == n)
if meta.windows then assert(t.module.load("./VALUE.LUA") == n) end
assert(meta.main and meta.url:match("/init%.lua$"))
local root = meta.url:gsub("init%.lua$", "")
local theme = t.module.load(root .. "lib/first%20load.lua")
assert(theme.value == n and theme == t.module.load("./lib/first load.lua"))
local loc = t.module.load("./lib/色 #%.lua")
local aliases = {loc.url, loc.filename, "./lib/../lib/色 #%.lua"}
if meta.windows then
    aliases[#aliases+1] = ".\\lib\\色 #%.lua"
    aliases[#aliases+1] = "./LIB/色 #%.LUA"
end
for _, path in ipairs(aliases) do assert(t.module.load(path) == loc) end
for _, suffix in ipairs({"?x", "#fragment", "%", "%00", "%2F", "%ff", "%5c"}) do
    assert(not pcall(t.module.load, loc.url .. suffix))
end
assert(loc.url:find("/lib/%E8%89%B2%20%23%25.lua", 1, true) and not loc.main)
assert(loc.dirname == meta.dirname .. "/lib" and loc.filename == loc.dirname .. "/色 #%.lua")
t.async.defer(function()
    assert(t.fs.read_text_file("lib/配色.txt") == "blue" and t.fs.read_file("./lib/配色.txt") == "blue")
    local data = t.fs.read_file("limit.bin")
    assert(#data == 1048576 and data:byte(-1) == 255)
    assert(not pcall(t.fs.read_text_file, "limit.bin"))
    for _, path in ipairs({"large.bin", "", "missing", "lib/配色.txt\0", "lib/配色.txt/", "lib/配色.txt/.."}) do
        assert(not pcall(t.fs.read_file, path))
    end
    t.set("main.title", "read")
end)
return { scrollback = { multiplier = n } }
