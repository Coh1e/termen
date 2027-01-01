local t = require("termen")
t.on("ready", function(s)
    assert(t.shared.get("seen") == 2)
    local target, pipe, timer
    timer = t.timer.every(20, function()
        local list, ids = t.session.list(), {}
        for _, peer in ipairs(list) do
            local info = peer:info()
            assert(not ids[peer.id] and info.id == peer.id and info.cols > 0 and info.rows > 0)
            assert(type(info.visible) == "boolean")
            ids[peer.id] = peer
        end
        assert(ids[s.id] and not s:info().pipe)
        if not target then
            if #list < 3 then return end
            for _, peer in ipairs(list) do
                if peer:info().pipe then pipe = peer elseif peer.id ~= s.id then target = peer end
            end
            assert(#list == 3 and target and pipe)
            target:set_mode("maximized")
        elseif not ids[target.id] and not ids[pipe.id] then
            timer:stop()
            for _, peer in ipairs({target, pipe}) do
                assert(not pcall(peer.info, peer) and not pcall(peer.set_mode, peer, "windowed"))
            end
            s:send(#list == 1 and "exit 38\r" or "exit 77\r")
        end
    end)
end)
return {}
