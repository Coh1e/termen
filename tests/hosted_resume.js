// This third window opens after rejected reloads. Require a fresh reply
// from the original writer, not just a title left on the screen.
termen.on("ready", () => {
    termen.sharedSet("challenge", 42);
    const timer = setInterval(() => {
        if (termen.sharedGet("answer") !== 43) return;
        clearInterval(timer);
        const ok = termen.sharedGet("old") === true &&
            termen.sharedGet("peer\0数据")?.version === 1 &&
            termen.sharedGet("seen") === 1;
        termen.sharedSet("departed", 4);
        termen.send(ok ? "exit 48\r" : "exit 78\r");
    }, 10);
});
