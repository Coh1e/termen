const reload=e=>{
    if (e.cols===99 && e.rows===37) termen.send("R");
};
const first=termen.on("reload",reload);
for (let i=1;i<1024;++i) termen.on("reload",reload);
termen.on("ready",reload);
try { termen.on("reload",reload); throw Error("accepted unreachable listener"); }
catch(e) { if (!(e instanceof RangeError)) throw e; }
termen.off(first);
termen.on("reload",reload);
setTimeout(()=>{},60000);
termen.on("resize",e=>termen.set("scrollback.multiplier",e.cols+e.rows));
termen.on("focus",()=>termen.send("A"));
termen.on("focus",()=>termen.send("B"));
termen.bind("F8",()=>termen.send("K"));
