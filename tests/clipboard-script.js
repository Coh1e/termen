termole.on("ready", () => {
    for (const args of [[], [42], ["a\0b"], ["x","y"], ["x".repeat(65537)]]) {
        let rejected = false;
        try { termole.clipboardWrite(...args); } catch { rejected = true; }
        if (!rejected) throw Error("invalid clipboard write accepted");
    }
    termole.clipboardWrite("");
    termole.clipboardWrite("脚本 🦀");
    let invalid=false;
    try { termole.clipboardRead(1); } catch { invalid=true; }
    if (!invalid) throw Error("accepted clipboardRead argument");
    termole.clipboardRead().then(text => {
        if (text !== "中文 🦀\r\nsecond") throw Error("incorrect clipboard text");
        termole.send("written");
        termole.clipboardRead().catch(() => termole.send("focus"));
    });
    termole.send("written");
});
termole.on("blur", () => {
    try { termole.clipboardWrite("denied"); } catch { termole.send("focus"); }
});
