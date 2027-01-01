local t = require("termen")
t.on("bell", function() t.set("main.title", "controller-ok") end)
t.on("ready", function(s)
    local sessions, initial = t.session.list(), {}
    local shell, pipe
    assert(#sessions == 3)
    for _, peer in ipairs(sessions) do
        local info = peer:info()
        assert(info.id == peer.id and info.cols > 0 and info.rows > 0 and type(info.visible) == "boolean")
        initial[peer.id] = true
        if info.pipe then pipe = peer elseif peer.id ~= s.id then shell = peer end
    end
    assert(shell and pipe and initial[s.id])
    for _, id in ipairs({0,-1,1.5,0/0,"1",2^32}) do assert(not pcall(t.session.get,id)) end
    assert(not pcall(shell.send,shell,string.rep("x",1048577)))
    t.process.run({"cmd.exe","/d","/c","exit","65"},nil,function(r)
        assert(not r.error and r.code == 65 and r.stdout == "" and r.stderr == "",tostring(r.code) .. "/" .. #r.stdout .. "/" .. #r.stderr)
        shell:send(("!cls & echo HOSTED&echo SECOND\r!"):sub(2,-2))
    end)
    local phase, launch = 0, 1
    local tool = t.getenv("TERMOLE_CONTROL")
    local path = tool:gsub('^"(.*)"$','%1')
    local dirs = {"src","tests","src"}
    local previous, timer
    timer = t.timer.every(20, function()
        local ids = {}
        for _, peer in ipairs(t.session.list()) do ids[peer.id] = peer end
        if phase == 0 then
            if not shell:text():find("^HOSTED\nSECOND") then return end
            shell:select_block(3,1,1,0)
            phase = 4
        elseif phase == 4 then
            if shell:selection() ~= "OST\nECO" then return end
            assert(s:selection() == nil)
            shell:select(0,0,5,0)
            phase = 1
        elseif phase == 1 then
            local text = shell:selection()
            if text ~= "HOSTED" then return end
            phase = -1
            t.process.run({path,"copy"},text,function(r)
                assert(not r.error and r.code == 0 and r.stdout == text)
                shell:select()
                phase = 2
            end)
        elseif phase == 2 then
            if shell:selection() ~= nil then return end
            for _, bad in ipairs({false,"","\t","abc\0def",string.rep("a",32767)}) do
                assert(not pcall(shell.launch,shell,bad))
            end
            shell:launch({path,"directory"})
            phase = 5
        elseif phase == 5 then
            for id, peer in pairs(ids) do
                if not initial[id] and not peer:info().pipe and peer:text():find("from peer/" .. dirs[launch],1,true) then
                    previous = id
                    peer:close()
                    launch = launch + 1
                    if launch > #dirs then pipe:close() phase = 3 return end
                    shell:send(tool .. " uri " .. (launch == 2 and "local" or "remote.invalid") .. "\r")
                    phase = 6
                    return
                end
            end
        elseif phase == 6 then
            local uri = shell:cwd()
            local prefix = launch == 2 and "file:///" or "file://remote.invalid/"
            if ids[previous] or uri:sub(-6) ~= "/tests" or uri:sub(1,#prefix) ~= prefix then return end
            shell:launch({path,"directory"})
            phase = 5
        elseif phase == 3 and not ids[pipe.id] then
            timer:stop()
            assert(not pcall(pipe.send,pipe,"exit 99\r"))
            shell:send("exit 43\r")
            s:send(tool .. " bell\r")
        end
    end)
end)
return {locked_title=true, bell={system=false}}
