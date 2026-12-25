termole.on("ready", () => {
    const timer = setInterval(() => {
        clearInterval(timer);
        termole.set("main.title", "Timer active");
        setTimeout(async () => {
            await Promise.resolve();
            termole.reload();
            termole.reload();
        }, 200);
    }, 25);
});
termole.on("reload", () => {
    setTimeout(() => termole.set("main.title", "Timer reloaded"), 20);
});
