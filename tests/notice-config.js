termen.set("main.app-id", "Termen.Test");
termen.set("desktop-notifications.command", "notify.exe ${title} ${action-argument}");
termen.set("desktop-notifications.command-action-argument", "--button ${action-label}");
termen.set("desktop-notifications.close", "close.exe ${id}");
termen.on("focus", () => termen.set("main.title", "updated"));
