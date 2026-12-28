function check(ok) {
    if (!ok) throw Error("session registry contract");
}
function rejects(fn) {
    try { fn(); } catch { return; }
    throw Error("invalid command accepted");
}
rejects(() => termole.sessions());
rejects(() => termole.openTerminal());
rejects(() => termole.closeSession(1));
rejects(() => termole.setWindowMode("fullscreen"));
let previous, step = 0;
termole.on("reload", () => {
    check(termole.sharedGet("retained") === 41);
    termole.sharedSet("removed", 2);
    termole.sharedSet("overwritten", 3);
    termole.send("ok");
});
termole.on("ready", () => {
    const local = termole.sessionInfo();
    let entries;
    Object.defineProperty(Object.prototype, "id", {set() { throw Error("inherited id"); }, configurable:true});
    Object.defineProperty(Array.prototype, 0, {set() { throw Error("inherited index"); }, configurable:true});
    try { entries = termole.sessions(); }
    finally { delete Array.prototype[0]; delete Object.prototype.id; }
    const current = entries.filter(s => s.current);
    check(current.length === 1 && current[0].id === local.id && !current[0].pipe);
    rejects(() => termole.sessions(1));
    if (step === 0) {
        termole.sharedSet("retained", 41);
        termole.sharedSet("overwritten", 1);
        check(entries.length === 2);
        const peer = entries.find(s => !s.current);
        check(peer.pipe && peer.id !== local.id);
        previous = peer.id;
        const other = termole.sessionInfo(peer.id);
        check(other.id === peer.id && other.cols === 10 && other.rows === 2 &&
              other.title === "窗口" && other.directoryUri === "file:///D:/demo");
        for (const args of [[], [1], ["bad"], ["fullscreen\0"], ["fullscreen", 0],
                            ["windowed", 1.5], ["windowed", NaN], ["windowed", "1"],
                            ["maximized", 999], ["fullscreen", peer.id, 1]])
            rejects(() => termole.setWindowMode(...args));
        // No owner tick is running on the fake peer. A timed-out request
        // must be withdrawn before that peer can service it.
        rejects(() => termole.send("late", peer.id));
        termole.openTerminal("echo ok", peer.id);
        rejects(() => termole.openTerminal(null, peer.id));
        termole.setWindowMode("maximized");
        for (let i=0;i<16;i++) termole.setWindowMode(i%2 ? "windowed" : "fullscreen", peer.id);
        rejects(() => termole.setWindowMode("maximized", peer.id));
    } else if (step === 1) {
        rejects(() => termole.sessionInfo(previous));
        check(termole.sharedGet("retained") === 41);
        check(termole.sharedGet("removed") === undefined);
        check(termole.sharedGet("overwritten") === undefined);
        termole.setWindowMode("maximized",previous);
    } else {
        check(entries.length === (step === 2 ? 2 : 1));
        rejects(() => termole.sessionInfo(previous));
        rejects(() => termole.setWindowMode("fullscreen", previous));
        if (step === 2) check(entries.some(s => !s.current && s.id !== previous));
        else {
            check(termole.sharedGet("retained") === undefined);
            for (const bad of [previous, 0, "1", 1.5, NaN, 2**32]) {
                rejects(() => termole.closeSession(bad));
                rejects(() => termole.openTerminal(null,bad));
                rejects(() => termole.send("bad",bad));
                rejects(() => termole.select(bad));
                rejects(() => termole.text("visible",bad));
            }
            termole.setWindowMode("windowed",local.id);
        }
    }
    termole.send(String(++step));
});
