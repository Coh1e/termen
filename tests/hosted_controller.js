// Same-Server control with no scripts on either peer. The shell reports
// its working directory and waits for the exact input from the controller.
termole.on("ready", () => {
    let shell, pipe, child, phase = 0;
    const timer = setInterval(() => {
        const list = termole.sessions();
        if (phase === 0) {
            if (list.length < 3) return;
            if (list.length !== 3) throw Error("extra session");
            shell = list.find(s => !s.current && !s.pipe).id;
            pipe = list.find(s => s.pipe).id;
            if (!termole.text("visible", shell).startsWith("HOSTED\nSECOND")) return;
            termole.selectBlock(3, 1, 1, 0, shell);
            if (termole.text("selected", shell) !== "OST\nECO" || termole.text("selected") !== null)
                throw Error("wrong block selection");
            termole.select(0, 0, 5, 0, shell);
            if (termole.text("selected", shell) !== "HOSTED") throw Error("wrong selection");
            termole.select(shell);
            if (termole.text("selected", shell) !== null) throw Error("selection not cleared");
            termole.openTerminal('echo "$TERMOLE_CHILD_MARK/${PWD##*/}"; exec sleep 30', shell);
            phase = 1;
        } else if (phase === 1) {
            const entry = list.find(s => !s.current && s.id !== shell && s.id !== pipe);
            if (!entry || !termole.text("visible", entry.id).includes("from-peer/peer-dir")) return;
            child = entry.id;
            termole.closeSession(child);
            termole.closeSession(pipe);
            phase = 2;
        } else if (phase === 2) {
            if (list.some(s => s.id === child || s.id === pipe)) return;
            for (const id of [child, pipe, 0, -1, 1.5, NaN, "1", 2**32]) {
                for (const call of [() => termole.send("bad", id), () => termole.text("visible", id),
                    () => termole.select(id), () => termole.openTerminal(null, id), () => termole.closeSession(id)]) {
                    try { call(); } catch { continue; }
                    throw Error("invalid session accepted");
                }
            }
            const input = Uint8Array.of(88, 111, 107, 13, 88);
            termole.send(input.subarray(1, 4), shell);
            input.fill(0);
            phase = 3;
        } else if (!list.some(s => s.id === shell)) {
            clearInterval(timer);
            termole.send("exit 38\r");
        }
    }, 20);
});
