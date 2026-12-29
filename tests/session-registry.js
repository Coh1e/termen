function check(ok) {
    if (!ok) throw Error("session registry contract");
}
function rejects(fn) {
    try { fn(); } catch { return; }
    throw Error("invalid command accepted");
}
rejects(() => termen.sessions());
rejects(() => termen.openTerminal());
rejects(() => termen.closeSession(1));
rejects(() => termen.setWindowMode("fullscreen"));
let previous, step = 0;
termen.on("reload", () => {
    check(termen.sharedGet("retained") === 41);
    termen.sharedSet("removed", 2);
    termen.sharedSet("overwritten", 3);
    termen.send("ok");
});
termen.on("ready", () => {
    const local = termen.sessionInfo();
    let entries;
    Object.defineProperty(Object.prototype, "id", {set() { throw Error("inherited id"); }, configurable:true});
    Object.defineProperty(Array.prototype, 0, {set() { throw Error("inherited index"); }, configurable:true});
    try { entries = termen.sessions(); }
    finally { delete Array.prototype[0]; delete Object.prototype.id; }
    const current = entries.filter(s => s.current);
    check(current.length === 1 && current[0].id === local.id && !current[0].pipe);
    rejects(() => termen.sessions(1));
    if (step === 0) {
        termen.sharedSet("retained", 41);
        termen.sharedSet("overwritten", 1);
        check(entries.length === 2);
        const peer = entries.find(s => !s.current);
        check(peer.pipe && peer.id !== local.id);
        previous = peer.id;
        const other = termen.sessionInfo(peer.id);
        check(other.id === peer.id && other.cols === 10 && other.rows === 2 &&
              other.title === "窗口" && other.directoryUri === "file:///D:/demo");
        for (const args of [[], [1], ["bad"], ["fullscreen\0"], ["fullscreen", 0],
                            ["windowed", 1.5], ["windowed", NaN], ["windowed", "1"],
                            ["maximized", 999], ["fullscreen", peer.id, 1]])
            rejects(() => termen.setWindowMode(...args));
        // No owner tick is running on the fake peer. A timed-out request
        // must be withdrawn before that peer can service it.
        rejects(() => termen.send("late", peer.id));
        termen.openTerminal("echo ok", peer.id);
        rejects(() => termen.openTerminal(null, peer.id));
        termen.setWindowMode("maximized");
        for (let i=0;i<16;i++) termen.setWindowMode(i%2 ? "windowed" : "fullscreen", peer.id);
        rejects(() => termen.setWindowMode("maximized", peer.id));
    } else if (step === 1) {
        rejects(() => termen.sessionInfo(previous));
        check(termen.sharedGet("retained") === 41);
        check(termen.sharedGet("removed") === undefined);
        check(termen.sharedGet("overwritten") === undefined);
        termen.setWindowMode("maximized",previous);
    } else {
        check(entries.length === (step === 2 ? 2 : 1));
        rejects(() => termen.sessionInfo(previous));
        rejects(() => termen.setWindowMode("fullscreen", previous));
        if (step === 2) check(entries.some(s => !s.current && s.id !== previous));
        else {
            check(termen.sharedGet("retained") === undefined);
            for (const bad of [previous, 0, "1", 1.5, NaN, 2**32]) {
                rejects(() => termen.closeSession(bad));
                rejects(() => termen.openTerminal(null,bad));
                rejects(() => termen.send("bad",bad));
                rejects(() => termen.select(bad));
                rejects(() => termen.text("visible",bad));
            }
            termen.setWindowMode("windowed",local.id);
        }
    }
    termen.send(String(++step));
});
