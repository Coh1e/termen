local t = require("termen")
t.timer.every(1, function() end)
assert(not pcall(error, "caught"))
error("candidate failure")
