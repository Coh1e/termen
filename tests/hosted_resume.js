// This third window opens after rejected reloads. Require a fresh reply
// from the original writer, not just a title left on the screen.
termole.on("ready", () => {
    termole.sharedSet("challenge", 42);
    const timer = setInterval(() => {
        if (termole.sharedGet("answer") !== 43) return;
        clearInterval(timer);
        const ok = termole.sharedGet("old") === true &&
            termole.sharedGet("peer\0数据")?.version === 1 &&
            termole.sharedGet("seen") === 1;
        termole.sharedSet("departed", 4);
        termole.send(ok ? "exit 48\r" : "exit 78\r");
    }, 10);
});
