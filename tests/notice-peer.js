termole.on("notification", e => termole.send("peer/" + e.appName + e.body + e.category));
