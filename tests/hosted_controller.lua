local t = require("termen")
t.on("ready",function(s)
    local shell, pipe, child, timer
    local phase = 0
    timer = t.timer.every(20,function()
        local list, ids = t.session.list(), {}
        for _, entry in ipairs(list) do ids[entry.id] = entry end
        if phase == 0 then
            if #list < 3 then return end
            assert(#list == 3)
            for _, entry in ipairs(list) do
                if entry:info().pipe then pipe = entry elseif entry.id ~= s.id then shell = entry end
            end
            if not shell:text():find("^HOSTED\nSECOND") then return end
            shell:select_block(3,1,1,0)
            assert(shell:selection()=="OST\nECO" and s:selection()==nil)
            shell:select(0,0,5,0)
            assert(shell:selection()=="HOSTED")
            shell:select()
            assert(shell:selection()==nil)
            shell:launch('echo "$TERMOLE_CHILD_MARK/${PWD##*/}"; exec sleep 30')
            phase = 1
        elseif phase == 1 then
            for id, entry in pairs(ids) do
                if id ~= s.id and id ~= shell.id and id ~= pipe.id then child = entry end
            end
            if not child or not child:text():find("from-peer/peer-dir",1,true) then return end
            child:close()
            pipe:close()
            phase = 2
        elseif phase == 2 then
            if ids[child.id] or ids[pipe.id] then return end
            for _, id in ipairs({child.id,pipe.id,0,-1,1.5,0/0,"1",2^32}) do assert(not pcall(t.session.get,id)) end
            for _, dead in ipairs({pipe,child}) do
                assert(not pcall(dead.send,dead,"bad") and not pcall(dead.text,dead))
                assert(not pcall(dead.select,dead) and not pcall(dead.launch,dead) and not pcall(dead.close,dead))
            end
            shell:send(("Xok\rX"):sub(2,4))
            phase = 3
        elseif not ids[shell.id] then
            timer:stop()
            s:send("exit 38\r")
        end
    end)
end)
return {}
