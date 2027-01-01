local t = require("termen")
local fs, meta = t.fs, t.module.entry
assert(t.getenv("TERMOLE_FILE_FIXTURE") == "中=文" and t.getenv("TERMOLE_MISSING_2FEA763") == nil)
local file = "./插件.bin"
fs.write_file(file, "")
assert(fs.read_file(file) == "" and fs.read_text_file(file) == "")
fs.write_file(file, string.rep("\0", 1048576))
assert(#fs.read_file(file) == 1048576)
fs.write_file(file, string.char(40,0,255,128,50):sub(2,4))
assert(not pcall(fs.read_text_file, file))
assert(not pcall(fs.write_file, file, string.rep("\0",1048577)))
assert(not pcall(fs.write_file, file, 42))
assert(not pcall(fs.write_text_file, file, string.char(237,160,128)))
for _, name in ipairs({"X=Y", "", "x\0"}) do assert(not pcall(t.getenv,name)) end
for _, path in ipairs({"missing",file.."\0", file.."/", file.."/.."}) do
    assert(not pcall(fs.read_file, path))
end
for _, path in ipairs({file.."\0x", "missing/dir/file", file..".", file.." "}) do
    assert(not pcall(fs.write_file,path,"wrong"))
end
assert(fs.read_file(file) == "\0\255\128")
fs.write_file(file,"中\0文")
local path = string.rep("long-plugin-directory/",13) .. "状态.txt"
assert(fs.read_text_file(path) == "before")
if meta.windows then
    local ok, err = pcall(fs.write_file, path, "locked")
    assert(not ok and err:find("FileReplaceFailed") and fs.read_text_file(path) == "before")
end
t.async.defer(function()
    for _, suffix in ipairs({"/","\\","/.","/sub/..","."," "}) do
        assert(not pcall(fs.write_file, path..suffix,"wrong") and fs.read_text_file(path) == "before")
    end
    fs.write_file("./"..path, "after")
    assert(fs.read_text_file(path) == "after")
    fs.write_file(meta.dirname.."/copy.bin", fs.read_file(file))
    assert(fs.read_text_file("copy.bin") == "中\0文")
    t.set("main.title", "ok")
end)
return {}
