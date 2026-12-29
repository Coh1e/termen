termen.on("ready", () => {
    termen.sharedSet("before",true);
    const timer = setInterval(() => {
        clearInterval(timer);
        if (termen.sharedGet("before")!==true) throw Error("missing shared data");
        termen.set("main.title", "Timer active");
        setTimeout(async () => {
            await Promise.resolve();
            termen.reload();
            termen.reload();
        }, 200);
    }, 25);
});
termen.on("reload", () => {
    if (termen.sharedGet("before")!==undefined) throw Error("shared data not reset");
    setTimeout(() => termen.set("main.title", "Timer reloaded"), 20);
});
