local t = require("termen")
local calls = 0
t.command.create("mark", function()
    calls = calls + 1
    return calls
end)
t.keymap.set("F7", function()
    t.set("scrollback.multiplier", 10 + t.command.execute("mark"))
end)
t.on("ready", function()
    for _, url in ipairs({"file:///bad", "http://a:b@localhost/", "http://bad\0url",
                          "http://a b/", "https://bad\\host/"}) do
        assert(not pcall(t.http.get, url, function() end))
    end
    local url = "http://127.0.0.1:" .. t.getenv("TERMOLE_HTTP_PORT") .. "/probe?q=2#ignored"
    local mode = t.getenv("TERMOLE_HTTP_MODE")
    local task = t.http.get(url, function(r)
        if mode == "failure" or mode == "truncated" or mode == "limit" then
            assert(r.error and r.status == 0 and #r.body == 0)
            if mode == "limit" then assert(r.error == "ResponseTooLarge") end
        else
            assert(not r.error and r.status == 404 and r.body == "\0\255A")
            local other = t.http.get(url, function() error("cancelled") end)
            assert(other:cancel() and not other:cancel())
        end
        t.set("scrollback.multiplier", 8)
    end)
    assert(not pcall(t.off, task) and not task.stop)
end)
return {}
