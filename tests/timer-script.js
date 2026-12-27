function rejects(fn) {
    try { fn(); } catch { return; }
    throw Error("expected failure");
}
rejects(() => termole.reload());
termole.set("cursor.beam-thickness","1px");
termole.on("ready",()=>termole.set("cursor.beam-thickness","4px"));
termole.on("promptStart",()=>{
    termole.set("cursor.beam-thickness","1px");
    termole.set("cursor.beam-thickness","-1px");
});
termole.on("inputStart",()=>termole.set("main.title","native title only"));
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
