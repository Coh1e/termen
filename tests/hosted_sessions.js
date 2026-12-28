// The shell and pipe peers have no scripts. Verify both snapshots before
// dispatching a mode change, then check that neither retired ID is usable.
termole.on("ready", () => {
    if (termole.sharedGet("seen") !== 2) throw Error("departed writer lost");
    const me = termole.sessionInfo().id;
    let target, pipe;
    const timer = setInterval(() => {
        const list = termole.sessions();
        const current = list.filter(s => s.current);
        if (current.length !== 1 || current[0].id !== me || current[0].pipe)
            throw Error("wrong current session");
        if (!target) {
            if (list.length < 3) return;
            const peer = list.find(s => !s.current && !s.pipe);
            const stream = list.find(s => s.pipe);
            if (list.length !== 3 || !peer || !stream || new Set(list.map(s => s.id)).size !== 3)
                throw Error("wrong peer identities");
            for (const entry of list) {
                const info = entry.current ? termole.sessionInfo() : termole.sessionInfo(entry.id);
                if (info.id !== entry.id || !info.cols || !info.rows || typeof info.visible !== "boolean")
                    throw Error("missing peer metadata");
            }
            pipe = stream.id;
            target = peer.id;
            termole.setWindowMode("maximized", target);
        } else if (!list.some(s => s.id === target || s.id === pipe)) {
            clearInterval(timer);
            let rejected = 0;
            for (const id of [target, pipe]) {
                try { termole.sessionInfo(id); } catch { ++rejected; }
                try { termole.setWindowMode("windowed", id); } catch { ++rejected; }
            }
            termole.send(rejected === 4 && list.length === 1 ? "exit 38\r" : "exit 77\r");
        }
    }, 20);
});
