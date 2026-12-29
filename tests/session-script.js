function check(condition) {
    if (!condition) throw Error("session callback contract");
}
function rejects(fn) {
    try { fn(); } catch { return; }
    throw Error("invalid input accepted");
}
rejects(() => termen.sessionInfo());
rejects(() => termen.text());
rejects(() => termen.send("early"));
rejects(() => termen.select());
rejects(() => termen.off(0.5));
rejects(() => termen.on("not-an-event", () => {}));

const first = termen.on("ready", e => {
    termen.off(first);
    termen.off(skip);
    termen.on("ready", () => {
        const info = termen.sessionInfo();
        check(!info.visible && info.alternateScreen);
        check(info.title === null && info.directoryUri === null);
        termen.send("later");
    });
    throw Error("intentional listener failure");
});
const skip = termen.on("ready", () => termen.send("skipped"));
const main = termen.on("ready", async e => {
    termen.off(main);
    await 0;
    check(e.type === "ready" && e.cols === 20 && e.rows === 2);
    const fields = ["id", "cols", "rows", "visible", "alternateScreen", "title", "directoryUri"];
    for (const name of fields)
        Object.defineProperty(Object.prototype, name, {
            configurable: true,
            set() { throw Error("inherited session setter " + name); }
        });
    let info;
    try {
        info = termen.sessionInfo();
        for (const name of fields) {
            const desc = Object.getOwnPropertyDescriptor(info, name);
            check(desc && desc.enumerable && desc.writable && desc.configurable);
        }
    } finally {
        for (const name of fields) delete Object.prototype[name];
    }
    check(info.cols === 20 && info.rows === 2 && info.visible && !info.alternateScreen);
    check(info.title === "窗口" && termen.sessionInfo(info.id).directoryUri === "file:///D:/demo");
    for (const id of [0, -1, 1.5, "1", null, 999]) rejects(() => termen.sessionInfo(id));
    rejects(() => termen.sessionInfo(info.id, 1));
    let rejected = false;
    try { termen.send(new Uint8Array(257)); }
    catch (err) { rejected = err.message === "cannot queue terminal input"; }
    check(rejected);
    check(termen.text() === "hello 世界\nlast");
    check(termen.text("visible") === termen.text());
    check(termen.text("scrollback") === "history\nhello 世界\nlast");
    check(termen.text("command-output") === null && termen.text("selected") === null);
    rejects(() => termen.text("visible\0"));
    rejects(() => termen.text("unknown"));
    termen.select(4,0,0,0);
    for (const n of [-1,20,0.5,NaN,65536]) rejects(() => termen.select(0,0,n,0));
    check(termen.text("selected") === "hello");
    termen.send(termen.text("selected") + "\0世界\r");
    const bytes = Uint8Array.of(1,0,255,128,2);
    termen.send(bytes.subarray(1,4));
    termen.send(Uint8Array.of(27,91,65).buffer);
    termen.send(new Uint16Array([0,0x1234,0]).subarray(1,2));
    const buffer = new ArrayBuffer(4,{maxByteLength:10});
    const tracking = new Uint16Array(buffer,2), fixed = new Uint16Array(buffer,2,1);
    buffer.resize(7);
    tracking.set([0x2211,0x4433]);
    termen.send(tracking);
    termen.send(fixed);
    buffer.resize(2);
    termen.send(tracking);
    rejects(() => termen.send(fixed));
    bytes.fill(0);
    termen.send(new ArrayBuffer(0));
    termen.send("🙂");
    termen.send(Uint8Array.of(0xed,0xa0,0x80));
    bytes.buffer.transferToFixedLength();
    for (const bad of [null,7,{},[1,2],bytes,bytes.buffer,"\ud800","a\udfff","\ud800x"])
        rejects(() => termen.send(bad));
    termen.selectBlock(2,1,1,0);
    check(termen.text("selected") === "el\nas");
    termen.select();
    check(termen.text("selected") === null);
    termen.send("done");
});
termen.on("bell", e => termen.send(e.type));
termen.on("notification", e => {
    if (e.appName) {
        check(e.appName === "工具" && e.category === "job" && !e.muted && e.soundName === "info");
        termen.send(e.appName + e.title + "/" + e.body + e.category);
        return;
    }
    check(e.muted && !e.appName && !e.category && !e.soundName && !e.button && !e.buttons.length);
    check(e.cols === 80 && e.rows === 24);
    termen.send(e.title + "/" + e.body);
});
termen.on("promptStart", e => termen.send(e.type));
termen.on("inputStart", e => termen.send(e.type));
const start = termen.on("commandStart", e => {
    check(e.cols === 80 && e.rows === 24);
    termen.off(start);
    termen.send(e.command);
});
termen.on("commandEnd", e => {
    check(e.error === "failure" && e.exitCode === null);
    termen.send(e.error);
});
termen.on("reload", () => {
    rejects(() => termen.sessionInfo());
    termen.send(termen.text("command-output"));
});
