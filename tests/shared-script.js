if (globalThis.isolated !== undefined) throw Error("realm leaked");
globalThis.isolated = 1;
termole.set("main.shell", "pwsh.exe");
termole.set("scrollback.multiplier", 2 + 3);
try { termole.set("main.font", "Wrong:size=nan"); } catch {}
await Promise.resolve();
termole.on("ready", () => {
    const obj = {n:7, text:"中文"};
    termole.sharedSet("__proto__", obj);
    termole.sharedSet("constructor", null);
    termole.sharedSet("a\0b", [false,"x\0y"]);
    termole.sharedSet("peer", 17);
    obj.n = 10;
    obj.self = obj;
    let rejected = 0;
    for (const value of [obj, undefined, () => {}, 1n]) {
        try { termole.sharedSet("__proto__", value); } catch { ++rejected; }
    }
    if (rejected !== 4) throw Error("non-JSON value accepted");
    termole.send("written");
});
termole.on("focus", () => {
    const value = termole.sharedGet("__proto__");
    if (value === undefined) {
        termole.send("empty");
        return;
    }
    if (value.text !== "中文" || termole.sharedGet("constructor") !== null ||
        termole.sharedGet("a") !== undefined || termole.sharedGet("a\0b")[1] !== "x\0y")
        throw Error("shared value changed");
    value.n = 99;
    termole.set("scrollback.multiplier", termole.sharedGet("__proto__").n);
});
termole.on("blur", () => {
    termole.set("scrollback.multiplier", termole.sharedGet("counter"));
});
