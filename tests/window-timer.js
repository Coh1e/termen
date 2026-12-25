termole.on("ready", () => {
    termole.sharedSet("before",true);
    const timer = setInterval(() => {
        clearInterval(timer);
        if (termole.sharedGet("before")!==true) throw Error("missing shared data");
        termole.set("main.title", "Timer active");
        setTimeout(async () => {
            await Promise.resolve();
            termole.reload();
            termole.reload();
        }, 200);
    }, 25);
});
termole.on("reload", () => {
    if (termole.sharedGet("before")!==undefined) throw Error("shared data not reset");
    setTimeout(() => termole.set("main.title", "Timer reloaded"), 20);
});
