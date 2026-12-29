if (globalThis.isolated !== undefined) throw Error("realm leaked");
globalThis.isolated = 1;
termen.set("main.shell", "pwsh.exe");
termen.set("scrollback.multiplier", 2 + 3);
try { termen.set("main.font", "Wrong:size=nan"); } catch {}
await Promise.resolve();
termen.on("ready", () => {
    const obj = {n:7, text:"中文"};
    termen.sharedSet("__proto__", obj);
    termen.sharedSet("constructor", null);
    termen.sharedSet("a\0b", [false,"x\0y"]);
    termen.sharedSet("peer", 17);
    obj.n = 10;
    obj.self = obj;
    let rejected = 0;
    for (const value of [obj, undefined, () => {}, 1n]) {
        try { termen.sharedSet("__proto__", value); } catch { ++rejected; }
    }
    if (rejected !== 4) throw Error("non-JSON value accepted");
    termen.send("written");
});
termen.on("focus", () => {
    const value = termen.sharedGet("__proto__");
    if (value === undefined) {
        termen.send("empty");
        return;
    }
    if (value.text !== "中文" || termen.sharedGet("constructor") !== null ||
        termen.sharedGet("a") !== undefined || termen.sharedGet("a\0b")[1] !== "x\0y")
        throw Error("shared value changed");
    value.n = 99;
    termen.set("scrollback.multiplier", termen.sharedGet("__proto__").n);
});
termen.on("blur", () => {
    termen.set("scrollback.multiplier", termen.sharedGet("counter"));
});
