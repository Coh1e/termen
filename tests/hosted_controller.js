// Same-Server control with no scripts on either peer. The shell reports
// its working directory and waits for the exact input from the controller.
termen.on("ready", () => {
    let shell, pipe, child, phase = 0;
    const timer = setInterval(() => {
        const list = termen.sessions();
        if (phase === 0) {
            if (list.length < 3) return;
            if (list.length !== 3) throw Error("extra session");
            shell = list.find(s => !s.current && !s.pipe).id;
            pipe = list.find(s => s.pipe).id;
            if (!termen.text("visible", shell).startsWith("HOSTED\nSECOND")) return;
            termen.selectBlock(3, 1, 1, 0, shell);
            if (termen.text("selected", shell) !== "OST\nECO" || termen.text("selected") !== null)
                throw Error("wrong block selection");
            termen.select(0, 0, 5, 0, shell);
            if (termen.text("selected", shell) !== "HOSTED") throw Error("wrong selection");
            termen.select(shell);
            if (termen.text("selected", shell) !== null) throw Error("selection not cleared");
            termen.openTerminal('echo "$TERMOLE_CHILD_MARK/${PWD##*/}"; exec sleep 30', shell);
            phase = 1;
        } else if (phase === 1) {
            const entry = list.find(s => !s.current && s.id !== shell && s.id !== pipe);
            if (!entry || !termen.text("visible", entry.id).includes("from-peer/peer-dir")) return;
            child = entry.id;
            termen.closeSession(child);
            termen.closeSession(pipe);
            phase = 2;
        } else if (phase === 2) {
            if (list.some(s => s.id === child || s.id === pipe)) return;
            for (const id of [child, pipe, 0, -1, 1.5, NaN, "1", 2**32]) {
                for (const call of [() => termen.send("bad", id), () => termen.text("visible", id),
                    () => termen.select(id), () => termen.openTerminal(null, id), () => termen.closeSession(id)]) {
                    try { call(); } catch { continue; }
                    throw Error("invalid session accepted");
                }
            }
            const input = Uint8Array.of(88, 111, 107, 13, 88);
            termen.send(input.subarray(1, 4), shell);
            input.fill(0);
            phase = 3;
        } else if (!list.some(s => s.id === shell)) {
            clearInterval(timer);
            termen.send("exit 38\r");
        }
    }, 20);
});
