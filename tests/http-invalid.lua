local t = require("termen")
t.keymap.set("F7", function() t.set("scrollback.multiplier", 99) end)
t.on("focus", function() error("discarded listener") end)
t.timer.every(1, function() error("discarded timer") end)
return { text_bindings = { bad = "F7" } }
