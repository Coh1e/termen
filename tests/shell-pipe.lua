local t = require("termen")
t.on("ready", function(s)
    local steps, fzf = {}, false
    local function expect(line, marker)
        steps[#steps+1] = {line=line, marker=marker}
    end
    expect([[echo 77| .\termen.exe --pipe -e findstr.exe /x 77]], "77")
    expect("echo CMD=%errorlevel%", "CMD=0")
    expect("where.exe fzf.exe >nul 2>&1 && echo HAS-FZF || echo NO-FZF", "FZF")
    local function powershell(exe)
        local function capture(name, input, command, expected)
            local key = exe .. "-" .. name .. "="
            expect("$LASTEXITCODE=123; $r=" .. input .. [[ | .\termen.exe --pipe ]] .. command ..
                '; "' .. key .. '[$r]/$LASTEXITCODE"', key .. expected)
        end
        expect(exe .. [[ -NoLogo -NoProfile -NoExit -Command "function prompt { 'READY-' + ']] .. exe ..
            [[>' }; if (Get-Command Set-PSReadLineOption -ErrorAction Ignore) { Set-PSReadLineOption -HistorySaveStyle SaveNothing }"]],
            "READY-" .. exe .. ">")
        capture("GOT", "1..1000", "-e findstr.exe /x 777", "[777]/0")
        capture("EMPTY", "1..10", "-e findstr.exe /x 999", "[]/1")
        if fzf then capture("FZF", "1..1000", "-W 60x15 -e fzf.exe --layout=reverse --query=777 --bind=load:accept", "[777]/0") end
        expect("exit 39")
        expect("echo " .. exe .. "-BACK=%errorlevel%", exe .. "-BACK=39")
    end
    local current, deadline, timer = {marker=">"}, t.timer.now()+12000
    local function advance()
        current = table.remove(steps,1)
        if not current then return s:send("exit 42\r") end
        deadline = t.timer.now()+12000
        t.timer.after(500,function()
            s:send(current.line .. "\r")
            if not current.marker then advance() end
        end)
    end
    timer = t.timer.every(50,function()
        if not current or not current.marker then return end
        local marker, text, hit = current.marker, s:text()
        for row in text:gmatch("[^\n]+") do
            row = row:match("^%s*(.-)%s*$")
            if row == marker or ((marker == ">" or marker:find(".exe-",1,true)) and row:sub(-#marker) == marker)
                or row == "HAS-"..marker or row == "NO-"..marker then hit=row break end
        end
        if not hit then
            if t.timer.now() < deadline then return end
            timer:stop()
            s:close()
            error("missing "..marker..": "..text:sub(-135))
        end
        if marker == "FZF" then
            fzf = hit == "HAS-FZF"
            if fzf then expect([[(for /L %i in (1,1,100) do @echo %i) | .\termen.exe --pipe -e fzf.exe --query=88 --bind=load:accept]], "88") end
            powershell("powershell.exe")
            expect("where.exe pwsh.exe >nul 2>&1 && echo HAS-PWSH || echo NO-PWSH", "PWSH")
        elseif hit == "HAS-PWSH" then powershell("pwsh.exe") end
        advance()
    end)
end)
return {}
