// The harness prepends a writer flag and a unique title prefix.
const snapshotKey = "peer\0数据";
if (writer) {
    termen.bind("F8", () => termen.set("main.title",
        prefix + "resumed-" + termen.sharedGet(snapshotKey).version));
    termen.bind("F7", () => {
        Promise.resolve().then(() => termen.sharedSet(snapshotKey, {version:99}));
        for (;;) {}
    });
    termen.bind("F9", () => {
        const request = Promise.reject("recovered");
        request.catch(() => termen.set("main.title",
            prefix + "peer-" + termen.sharedGet("departed")));
        return request;
    });
}
function consume(version) {
    const timer = setInterval(() => {
        const data = termen.sharedGet(snapshotKey);
        if (data?.version !== version) return;
        clearInterval(timer);
        data.version = 0;
        if (termen.sharedGet(snapshotKey).version !== version) throw Error("mutable shared snapshot");
        termen.sharedSet("seen", version);
        termen.set("main.title", prefix + version);
    }, 10);
}
termen.on("ready", () => {
    if (writer) {
        termen.sharedSet(snapshotKey, {version:1});
        termen.sharedSet("old", true);
        setInterval(() => {
            if (termen.sharedGet("challenge") === 42 && termen.sharedGet("answer") !== 43)
                termen.sharedSet("answer", 43);
            if (termen.sharedGet("old") !== true) termen.set("main.title", "lost-on-failure");
        }, 10);
        const cycle = {};
        cycle.self = cycle;
        try { termen.sharedSet(snapshotKey, cycle); } catch {}
    } else consume(1);
});
termen.on("reload", () => {
    if (termen.sharedGet("old") !== undefined) throw Error("stale server data");
    if (writer) termen.sharedSet(snapshotKey, {version:2});
    else consume(2);
});
