termole.set("main.locked-title", true);
termole.set("bell.system", false);
termole.on("bell", () => termole.set("main.title", "controller-ok"));
termole.on("ready", () => {
  const sessions = termole.sessions();
  if (sessions.length !== 3 || sessions.filter(s => s.current).length !== 1) throw Error();
  const shell = sessions.find(s => !s.current && !s.pipe).id;
  const pipe = sessions.find(s => s.pipe).id;
  for (const s of sessions) {
    const info = s.current ? termole.sessionInfo() : termole.sessionInfo(s.id);
    if (info.id !== s.id || !info.cols || !info.rows || typeof info.visible !== "boolean") throw Error("session snapshot");
  }
  let errors = 0;
  for (const bad of [0, -1, 1.5, NaN, '1', 2**32]) {
    try { termole.closeSession(bad); } catch { errors++; }
  }
  if (errors !== 6) throw Error();
  try { termole.send("x".repeat(1048577), shell); } catch { errors++; }
  if (errors !== 7) throw Error();
  termole.run("cmd.exe /d /c exit 65", result => {
    if (result.error !== null || result.code !== 65 || result.stdout.byteLength || result.stderr.byteLength) throw Error();
    const input = Uint8Array.from("!cls & echo HOSTED&echo SECOND\r!", c => c.charCodeAt(0));
    termole.send(input.subarray(1, -1), shell);
    input.fill(0);
  });
  let phase = 0;
  let previousChild;
  let launch = 0;
  const expectedDirs = ["src", "tests", "src"];
  const tool = termen.getenv("TERMOLE_CONTROL");
  const probe = tool + " directory";
  const timer = setInterval(() => {
    if (phase === 0) {
      if (!termole.text("visible", shell).startsWith("HOSTED\nSECOND")) return;
      termole.selectBlock(3, 1, 1, 0, shell);
      phase = 4;
    } else if (phase === 4) {
      if (termole.text("selected", shell) !== "OST\nECO") return;
      if (termole.text("selected") !== null) throw Error("wrong selection owner");
      termole.select(0, 0, 5, 0, shell);
      phase = 1;
    } else if (phase === 1) {
      const snapshot = termole.text("selected", shell);
      if (snapshot !== "HOSTED") return;
      phase = -1;
      termole.run(tool + " copy", snapshot, r => {
        if (r.error || r.code !== 0 || String.fromCharCode(...new Uint8Array(r.stdout)) !== snapshot) throw Error();
        termole.select(shell);
        phase = 2;
      });
    } else if (phase === 2) {
      if (termole.text("selected", shell) !== null) return;
      for (const args of [[false], [""], ["\t"], ["abc\0def"], ["a".repeat(32767)], [null, 0], [null, shell, 1]]) {
        try { termole.openTerminal(...args); } catch { continue; }
        throw Error("accepted invalid launch");
      }
      termole.openTerminal(probe, shell);
      phase = 5;
    } else if (phase === 5) {
      const child = termole.sessions().find(s => !sessions.some(old => old.id === s.id));
      if (!child || child.pipe || !termole.text("visible", child.id).includes("from peer/" + expectedDirs[launch])) return;
      previousChild = child.id;
      termole.closeSession(child.id);
      if (++launch === expectedDirs.length) {
        termole.closeSession(pipe);
        phase = 3;
        return;
      }
      const host = launch === 1 ? "" : "remote.invalid";
      termole.send(tool + " uri " + (host || "local") + "\r", shell);
      phase = 6;
    } else if (phase === 6) {
      if (termole.sessions().some(s => s.id === previousChild)) return;
      const uri = termole.sessionInfo(shell).directoryUri;
      if (!uri?.endsWith("/tests") || !uri.startsWith(launch === 1 ? "file:///" : "file://remote.invalid/")) return;
      termole.openTerminal(probe, shell);
      phase = 5;
    } else if (phase === 3 && !termole.sessions().some(s => s.id === pipe)) {
      clearInterval(timer);
      try { termole.send("exit 99\r", pipe); } catch {
        termole.send("exit 43\r", shell);
        termole.send(tool + " bell\r");
      }
    }
  }, 20);
});
