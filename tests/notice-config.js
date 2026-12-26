termole.set("main.app-id", "Termole.Test");
termole.set("desktop-notifications.command", "notify.exe ${title} ${action-argument}");
termole.set("desktop-notifications.command-action-argument", "--button ${action-label}");
termole.set("desktop-notifications.close", "close.exe ${id}");
termole.on("focus", () => termole.set("main.title", "updated"));
