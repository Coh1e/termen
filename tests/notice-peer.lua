local t = require("termen")
t.on("notification", function(s, e)
    s:send("peer/" .. e.app_name .. e.body .. e.category)
end)
return {}
