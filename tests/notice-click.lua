local t = require("termen")
local id
id = t.on("notificationClick", function(_, e)
    assert(not getmetatable(e) and not getmetatable(e.buttons))
    assert(e.type == "notificationClick" and e.cols == 90 and e.rows == 32)
    assert(e.title == "A" and e.body == "B")
    assert(e.app_name == "工具" and e.category == "job,done")
    assert(e.button == 2 and table.concat(e.buttons,",") == "A&B,打开🦀")
    t.off(id)
    t.set("main.title", "clicked")
end)
return {}
