local t = require("termen")
t.module.load("./init.lua")
assert(loaded)
local function check(s)
    t.async.run(function()
        t.set("main.working-directory", "../目录 space")
        if t.process.run(command).code ~= 42 then return s:send("exit 71\r") end
        if t.process.run(command).code ~= 42 then return s:send("exit 72\r") end
        t.set("main.working-directory", ".")
        s:send("exit " .. (t.process.run(command).code == expected and expected or 73) .. "\r")
    end)
end
local fs = t.fs
if expected == 44 and fs.read_text_file("phase") == "reject" then
    fs.write_file("phase","rejected")
    error("intentional hosted reload failure")
end
t.on("ready", function(s)
    if expected ~= 44 then return check(s) end
    t.shared.set("before",44)
    fs.write_file("phase","reject")
    local retry
    retry = t.timer.every(25,function()
        if fs.read_text_file("phase") ~= "rejected" then return end
        retry:stop()
        if t.shared.get("before") ~= 44 then return s:send("exit 74\r") end
        fs.write_file("phase","retry")
        t.reload()
    end)
    t.reload()
end)
t.on("reload", function(s)
    if expected ~= 44 or fs.read_text_file("phase") ~= "retry" or t.shared.get("before") ~= nil then
        return s:send("exit 75\r")
    end
    fs.write_file("phase","committed")
    check(s)
end)
return {}
