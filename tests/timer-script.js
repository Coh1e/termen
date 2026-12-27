function rejects(fn) {
    try { fn(); } catch { return; }
    throw Error("expected failure");
}
rejects(() => termole.reload());
termole.set("main.shell","custom.exe");
termole.set("environment.TEST.name","中文");
termole.set("main.term","original");
termole.set("main.word-delimiters","/。");
termole.set("scrollback.indicator-format","历史");
termole.set("main.font","Consolas:weight=medium:slant=oblique");
termole.set("main.font-bold","Courier New:weight=bold:size=12");
termole.set("key-bindings.pipe-visible","[example.exe] F7");
termole.set("key-bindings.pipe-selected",["[a.exe] F1 F2","[b.exe] F3"]);
termole.set("mouse-bindings.pipe-selected",["[one.exe] Alt+BTN_LEFT","[two.exe] Alt+BTN_LEFT-2"]);
for (const bad of [[],["[bad.exe] F4","oops"],[null],new Array(1025)])
    rejects(()=>termole.set("key-bindings.pipe-selected",bad));
termole.set("search-bindings.cursor-home","F8");
termole.set("regex:id.regex","id:([0-9]+)");
termole.set("url.regex","(https://[[:alpha:]]+)");
termole.set("key-bindings.regex-copy","[id] F10");
termole.set("text-bindings.a.\\x00b","F6");
termole.set("url-bindings.toggle-url-visible","F9");
termole.set("mouse-bindings.pipe-visible","[alternate.exe] Alt+BTN_RIGHT");
termole.set("cursor.beam-thickness","1px");
termole.on("ready",()=>termole.set("cursor.beam-thickness","4px"));
termole.on("promptStart",()=>{
    termole.set("main.locked-title",true);
    termole.set("cursor.beam-thickness","1px");
    termole.set("cursor.beam-thickness","-1px");
});
termole.on("inputStart",()=>{
    rejects(()=>termole.set("main.locked-title","true"));
    termole.set("main.locked-title",true);
    termole.set("main.title","input-queued");
});
for (const value of [-1,2**31,NaN,Infinity,"10"]) rejects(() => setTimeout(()=>{},value));
rejects(() => setInterval(null));
const handled=Promise.reject("handled later");
Promise.resolve().then(()=>handled.catch(()=>{}));
clearTimeout(setTimeout(()=>termole.send("cancelled")));
const id=setInterval(()=>{
    clearInterval(id);
    termole.set("scrollback.multiplier",7);
    termole.set("tweak.surface-bit-depth","10-bit");
    rejects(()=>termole.set("tweak.surface-bit-depth","12-bit"));
    setTimeout(async ()=>{
        await 0;
        termole.set("scrollback.multiplier",8);
    });
},0);
const listener=termole.on("focus",()=>{
    termole.send("focus");
    termole.reload();
    termole.set("scrollback.multiplier",99);
    throw Error("reject focus change");
});
for (const delta of [0.5,2**32,-(2**32),NaN,Infinity]) {
    clearTimeout(id+delta);
    clearInterval(id+delta);
    rejects(()=>termole.off(listener+delta));
}
termole.on("blur",async ()=>{
    await 0;
    termole.reload();
    termole.reload();
    termole.set("scrollback.multiplier",9);
});
termole.on("reload",()=>termole.reload());
termole.on("resize",()=>{
    const p=Promise.reject("retry");
    p.catch(()=>termole.reload());
    return p;
});
setTimeout(()=>{
    termole.set("main.title","discard");
    termole.set("main.term","discard");
    termole.set("scrollback.multiplier",99);
    throw {toString(){termole.send("unexpected");return "rollback";}};
});
setTimeout(()=>{
    termole.set("scrollback.multiplier",99);
    termole.reload();
    Promise.resolve().then(()=>{throw Error("detached callback");});
});
setTimeout(()=>{
    const p=Promise.reject("recovered");
    Promise.resolve().then(()=>p.catch(()=>termole.set("scrollback.multiplier",termole.sharedGet("peer"))));
    return p;
});
setTimeout(()=>{
    termole.sharedSet("counter",7);
    Promise.resolve().then(()=>{termole.sharedSet("counter",99);termole.send("stale");});
    for (;;) {}
});
setTimeout(function again(){Promise.resolve().then(again);});
setTimeout(async ()=>{
    await 0;
    termole.set("scrollback.multiplier",13);
});
