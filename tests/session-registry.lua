local t = require("termen")
local function rejects(fn, ...)
    assert(not pcall(fn, ...), "invalid command accepted")
end
rejects(t.session.list)
rejects(t.session.current)
rejects(t.session.get, 1)

local previous, step = nil, 0
t.on("reload", function(current)
    assert(t.shared.get("retained") == 41)
    t.shared.set("removed", 2)
    t.shared.set("overwritten", 3)
    current:send("ok")
end)

t.on("ready", function(current)
    local entries = t.session.list()
    assert(entries[1].id == current.id and not current:info().pipe)
    rejects(t.session.list, 1)
    if step == 0 then
        t.shared.set("retained", 41)
        t.shared.set("overwritten", 1)
        assert(#entries == 2)
        previous = entries[2]
        local info = previous:info()
        assert(info.pipe and info.id ~= current.id and info.id == previous.id)
        assert(info.cols == 10 and info.rows == 2 and info.title == "窗口")
        assert(info.directory == "file:///D:/demo")
        for _, mode in ipairs({ 1, "bad", "fullscreen\0" }) do
            rejects(current.set_mode, current, mode)
        end
        rejects(current.set_mode, current)
        rejects(current.set_mode, current, "windowed", 1)
        rejects(t.session.get, 999)
        -- A peer without an owner tick must withdraw timed out requests.
        rejects(previous.send, previous, "late")
        previous:launch("echo ok")
        rejects(previous.launch, previous)
        current:set_mode("maximized")
        for i = 1, 16 do previous:set_mode(i % 2 == 0 and "windowed" or "fullscreen") end
        rejects(previous.set_mode, previous, "maximized")
    elseif step == 1 then
        rejects(previous.info, previous)
        assert(t.shared.get("retained") == 41)
        assert(t.shared.get("removed") == nil and t.shared.get("overwritten") == nil)
        previous:set_mode("maximized")
    else
        assert(#entries == (step == 2 and 2 or 1))
        rejects(previous.info, previous)
        rejects(previous.set_mode, previous, "fullscreen")
        if step == 2 then
            assert(entries[2].id ~= previous.id)
        else
            assert(t.shared.get("retained") == nil)
            for _, id in ipairs({ previous.id, 0, "1", 1.5, 0/0, 2^32 }) do
                rejects(t.session.get, id)
                local stale = { id = id }
                rejects(previous.close, stale)
                rejects(previous.launch, stale)
                rejects(previous.send, stale, "bad")
                rejects(previous.select, stale)
                rejects(previous.text, stale)
            end
            current:set_mode("windowed")
        end
    end
    step = step + 1
    current:send(tostring(step))
end)
return {}
