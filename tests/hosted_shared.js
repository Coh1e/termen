// The harness prepends a writer flag and a unique title prefix.
const snapshotKey = "peer\0数据";
if (writer) {
    termole.bind("F8", () => termole.set("main.title",
        prefix + "resumed-" + termole.sharedGet(snapshotKey).version));
    termole.bind("F7", () => {
        Promise.resolve().then(() => termole.sharedSet(snapshotKey, {version:99}));
        for (;;) {}
    });
    termole.bind("F9", () => {
        const request = Promise.reject("recovered");
        request.catch(() => termole.set("main.title",
            prefix + "peer-" + termole.sharedGet("departed")));
        return request;
    });
}
function consume(version) {
    const timer = setInterval(() => {
        const data = termole.sharedGet(snapshotKey);
        if (data?.version !== version) return;
        clearInterval(timer);
        data.version = 0;
        if (termole.sharedGet(snapshotKey).version !== version) throw Error("mutable shared snapshot");
        termole.sharedSet("seen", version);
        termole.set("main.title", prefix + version);
    }, 10);
}
termole.on("ready", () => {
    if (writer) {
        termole.sharedSet(snapshotKey, {version:1});
        termole.sharedSet("old", true);
        setInterval(() => {
            if (termole.sharedGet("challenge") === 42 && termole.sharedGet("answer") !== 43)
                termole.sharedSet("answer", 43);
            if (termole.sharedGet("old") !== true) termole.set("main.title", "lost-on-failure");
        }, 10);
        const cycle = {};
        cycle.self = cycle;
        try { termole.sharedSet(snapshotKey, cycle); } catch {}
    } else consume(1);
});
termole.on("reload", () => {
    if (termole.sharedGet("old") !== undefined) throw Error("stale server data");
    if (writer) termole.sharedSet(snapshotKey, {version:2});
    else consume(2);
});
