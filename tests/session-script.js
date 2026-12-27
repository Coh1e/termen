function check(condition) {
    if (!condition) throw Error("session callback contract");
}
function rejects(fn) {
    try { fn(); } catch { return; }
    throw Error("invalid input accepted");
}
rejects(() => termole.sessionInfo());
rejects(() => termole.text());
rejects(() => termole.send("early"));
rejects(() => termole.select());
rejects(() => termole.off(0.5));
rejects(() => termole.on("not-an-event", () => {}));

const first = termole.on("ready", e => {
    termole.off(first);
    termole.off(skip);
    termole.on("ready", () => {
        const info = termole.sessionInfo();
        check(!info.visible && info.alternateScreen);
        check(info.title === null && info.directoryUri === null);
        termole.send("later");
    });
    throw Error("intentional listener failure");
});
const skip = termole.on("ready", () => termole.send("skipped"));
const main = termole.on("ready", async e => {
    termole.off(main);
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
        info = termole.sessionInfo();
        for (const name of fields) {
            const desc = Object.getOwnPropertyDescriptor(info, name);
            check(desc && desc.enumerable && desc.writable && desc.configurable);
        }
    } finally {
        for (const name of fields) delete Object.prototype[name];
    }
    check(info.cols === 20 && info.rows === 2 && info.visible && !info.alternateScreen);
    check(info.title === "窗口" && termole.sessionInfo(info.id).directoryUri === "file:///D:/demo");
    for (const id of [0, -1, 1.5, "1", null, 999]) rejects(() => termole.sessionInfo(id));
    rejects(() => termole.sessionInfo(info.id, 1));
    let rejected = false;
    try { termole.send(new Uint8Array(257)); }
    catch (err) { rejected = err.message === "cannot queue terminal input"; }
    check(rejected);
    check(termole.text() === "hello 世界\nlast");
    check(termole.text("visible") === termole.text());
    check(termole.text("scrollback") === "history\nhello 世界\nlast");
    check(termole.text("command-output") === null && termole.text("selected") === null);
    rejects(() => termole.text("visible\0"));
    rejects(() => termole.text("unknown"));
    termole.select(4,0,0,0);
    for (const n of [-1,20,0.5,NaN,65536]) rejects(() => termole.select(0,0,n,0));
    check(termole.text("selected") === "hello");
    termole.send(termole.text("selected") + "\0世界\r");
    const bytes = Uint8Array.of(1,0,255,128,2);
    termole.send(bytes.subarray(1,4));
    termole.send(Uint8Array.of(27,91,65).buffer);
    termole.send(new Uint16Array([0,0x1234,0]).subarray(1,2));
    const buffer = new ArrayBuffer(4,{maxByteLength:10});
    const tracking = new Uint16Array(buffer,2), fixed = new Uint16Array(buffer,2,1);
    buffer.resize(7);
    tracking.set([0x2211,0x4433]);
    termole.send(tracking);
    termole.send(fixed);
    buffer.resize(2);
    termole.send(tracking);
    rejects(() => termole.send(fixed));
    bytes.fill(0);
    termole.send(new ArrayBuffer(0));
    termole.send("🙂");
    termole.send(Uint8Array.of(0xed,0xa0,0x80));
    bytes.buffer.transferToFixedLength();
    for (const bad of [null,7,{},[1,2],bytes,bytes.buffer,"\ud800","a\udfff","\ud800x"])
        rejects(() => termole.send(bad));
    termole.selectBlock(2,1,1,0);
    check(termole.text("selected") === "el\nas");
    termole.select();
    check(termole.text("selected") === null);
    termole.send("done");
});
termole.on("bell", e => termole.send(e.type));
termole.on("notification", e => {
    if (e.appName) {
        check(e.appName === "工具" && e.category === "job" && !e.muted && e.soundName === "info");
        termole.send(e.appName + e.title + "/" + e.body + e.category);
        return;
    }
    check(e.muted && !e.appName && !e.category && !e.soundName && !e.button && !e.buttons.length);
    check(e.cols === 80 && e.rows === 24);
    termole.send(e.title + "/" + e.body);
});
termole.on("promptStart", e => termole.send(e.type));
termole.on("inputStart", e => termole.send(e.type));
const start = termole.on("commandStart", e => {
    check(e.cols === 80 && e.rows === 24);
    termole.off(start);
    termole.send(e.command);
});
termole.on("commandEnd", e => {
    check(e.error === "failure" && e.exitCode === null);
    termole.send(e.error);
});
termole.on("reload", () => {
    rejects(() => termole.sessionInfo());
    termole.send(termole.text("command-output"));
});
