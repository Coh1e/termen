local t = require("termen")
local args = t.app.args()
assert(t.app.isolated and t.app.jit and t.api.context == "app")
assert(not t.session and not t.window and not t.set and not t.clipboard)
assert(t.getenv("PATH") or t.getenv("Path"))
if args[1] == "trusted" or args[1] == "abrupt" then
    local ffi = require("ffi")
    assert(ffi.sizeof("int32_t") == 4)
    if args[1] == "abrupt" then
        ffi.cdef("void exit(int);")
        ffi.C.exit(37)
    end
    t.stdout.write("trusted")
    t.app.exit(0)
elseif args[1] == "hang" then
    t.stdout.write("started")
    while true do end
else
    assert(not pcall(require,"ffi"))
    t.async.run(function()
        local result = t.process.run({args[2], "--version"})
        assert(result.code == 0 and result.stdout:find("^Termen "))
        local bytes = ""
        t.process.open({args[2], "--version"}, {}, function(r)
            assert(not r.error)
            bytes = bytes .. r.stdout
            if r.done then
                assert(r.code == 0 and bytes == result.stdout)
                t.stdout.write("isolated")
                t.app.exit(0)
            end
        end):finish()
    end)
end
