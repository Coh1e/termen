function rejects(fn) {
    try { fn(); } catch { return; }
    throw Error("expected failure");
}
rejects(() => termen.reload());
termen.set("main.shell","custom.exe");
termen.set("environment.TEST.name","中文");
termen.set("main.term","original");
termen.set("main.word-delimiters","/。");
termen.set("scrollback.indicator-format","历史");
termen.set("main.font","Consolas:weight=medium:slant=oblique");
termen.set("main.font-bold","Courier New:weight=bold:size=12");
termen.set("key-bindings.pipe-visible","[example.exe] F7");
termen.set("key-bindings.pipe-selected",["[a.exe] F1 F2","[b.exe] F3"]);
termen.set("mouse-bindings.pipe-selected",["[one.exe] Alt+BTN_LEFT","[two.exe] Alt+BTN_LEFT-2"]);
for (const bad of [[],["[bad.exe] F4","oops"],[null],new Array(1025)])
    rejects(()=>termen.set("key-bindings.pipe-selected",bad));
termen.set("search-bindings.cursor-home","F8");
termen.set("regex:id.regex","id:([0-9]+)");
termen.set("url.regex","(https://[[:alpha:]]+)");
termen.set("key-bindings.regex-copy","[id] F10");
termen.set("text-bindings.a.\\x00b","F6");
termen.set("url-bindings.toggle-url-visible","F9");
termen.set("mouse-bindings.pipe-visible","[alternate.exe] Alt+BTN_RIGHT");
termen.set("cursor.beam-thickness","1px");
termen.on("ready",()=>termen.set("cursor.beam-thickness","4px"));
termen.on("promptStart",()=>{
    termen.set("main.locked-title",true);
    termen.set("cursor.beam-thickness","1px");
    termen.set("cursor.beam-thickness","-1px");
});
termen.on("inputStart",()=>{
    rejects(()=>termen.set("main.locked-title","true"));
    termen.set("main.locked-title",true);
    termen.set("main.title","input-queued");
});
for (const value of [-1,2**31,NaN,Infinity,"10"]) rejects(() => setTimeout(()=>{},value));
rejects(() => setInterval(null));
const handled=Promise.reject("handled later");
Promise.resolve().then(()=>handled.catch(()=>{}));
clearTimeout(setTimeout(()=>termen.send("cancelled")));
const id=setInterval(()=>{
    clearInterval(id);
    termen.set("scrollback.multiplier",7);
    termen.set("tweak.surface-bit-depth","10-bit");
    rejects(()=>termen.set("tweak.surface-bit-depth","12-bit"));
    setTimeout(async ()=>{
        await 0;
        termen.set("scrollback.multiplier",8);
    });
},0);
const listener=termen.on("focus",()=>{
    termen.send("focus");
    termen.reload();
    termen.set("scrollback.multiplier",99);
    throw Error("reject focus change");
});
for (const delta of [0.5,2**32,-(2**32),NaN,Infinity]) {
    clearTimeout(id+delta);
    clearInterval(id+delta);
    rejects(()=>termen.off(listener+delta));
}
termen.on("blur",async ()=>{
    await 0;
    termen.reload();
    termen.reload();
    termen.set("scrollback.multiplier",9);
});
termen.on("reload",()=>termen.reload());
termen.on("resize",()=>{
    const p=Promise.reject("retry");
    p.catch(()=>termen.reload());
    return p;
});
setTimeout(()=>{
    termen.set("main.title","discard");
    termen.set("main.term","discard");
    termen.set("scrollback.multiplier",99);
    throw {toString(){termen.send("unexpected");return "rollback";}};
});
setTimeout(()=>{
    termen.set("scrollback.multiplier",99);
    termen.reload();
    Promise.resolve().then(()=>{throw Error("detached callback");});
});
setTimeout(()=>{
    const p=Promise.reject("recovered");
    Promise.resolve().then(()=>p.catch(()=>termen.set("scrollback.multiplier",termen.sharedGet("peer"))));
    return p;
});
setTimeout(()=>{
    termen.sharedSet("counter",7);
    Promise.resolve().then(()=>{termen.sharedSet("counter",99);termen.send("stale");});
    for (;;) {}
});
setTimeout(function again(){Promise.resolve().then(again);});
setTimeout(async ()=>{
    await 0;
    termen.set("scrollback.multiplier",13);
});
