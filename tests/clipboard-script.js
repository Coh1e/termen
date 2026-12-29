termen.on("ready", () => {
    for (const args of [[], [42], ["a\0b"], ["x","y"], ["x".repeat(65537)]]) {
        let rejected = false;
        try { termen.clipboardWrite(...args); } catch { rejected = true; }
        if (!rejected) throw Error("invalid clipboard write accepted");
    }
    termen.clipboardWrite("");
    termen.clipboardWrite("脚本 🦀");
    let invalid=false;
    try { termen.clipboardRead(1); } catch { invalid=true; }
    if (!invalid) throw Error("accepted clipboardRead argument");
    termen.clipboardRead().then(text => {
        if (text !== "中文 🦀\r\nsecond") throw Error("incorrect clipboard text");
        termen.send("written");
        termen.clipboardRead().catch(() => termen.send("focus"));
    });
    termen.send("written");
});
termen.on("blur", () => {
    try { termen.clipboardWrite("denied"); } catch { termen.send("focus"); }
});
