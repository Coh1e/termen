// The other hosted window has no script. It must still publish metadata,
// process delegated commands on its own UI thread, and retire its ID.
termole.on("ready", () => {
    if (termole.sharedGet("seen") !== 2) throw Error("departed writer lost");
    const me = termole.sessionInfo().id;
    let target;
    const timer = setInterval(() => {
        const list = termole.sessions();
        if (!list.some(s => s.current && s.id === me)) throw Error("missing current session");
        if (!target) {
            const peer = list.find(s => !s.current);
            if (!peer) return;
            const info = termole.sessionInfo(peer.id);
            if (info.id !== peer.id || !info.cols || !info.rows) throw Error("missing peer metadata");
            target = peer.id;
            termole.setWindowMode("maximized", target);
        } else if (!list.some(s => s.id === target)) {
            clearInterval(timer);
            let rejected = 0;
            try { termole.sessionInfo(target); } catch { ++rejected; }
            try { termole.setWindowMode("windowed", target); } catch { ++rejected; }
            termole.send(rejected === 2 ? "exit 38\r" : "exit 77\r");
        }
    }, 20);
});
