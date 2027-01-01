local t = require("termen")
t.on("focus", function() t.set("main.title", "updated") end)
return {
    app_id = "Termen.Test",
    desktop_notifications = {
        command = "notify.exe ${title} ${action-argument}",
        command_action_argument = "--button ${action-label}",
        close = "close.exe ${id}",
    },
}
