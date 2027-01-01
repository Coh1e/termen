local t = require("termen")
t.on("reload", function() t.set("main.title", "new") end)
t.command.create("test.增加", function() return 42 end)
t.keymap.set("F8", function() t.set("scrollback.multiplier", t.command.execute("test.增加")) end)
return {}
