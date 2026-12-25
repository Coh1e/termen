const reload=e=>{
    if (e.cols===99 && e.rows===37) termole.send("R");
};
const first=termole.on("reload",reload);
for (let i=1;i<1024;++i) termole.on("reload",reload);
termole.on("ready",reload);
try { termole.on("reload",reload); throw Error("accepted unreachable listener"); }
catch(e) { if (!(e instanceof RangeError)) throw e; }
termole.off(first);
termole.on("reload",reload);
setTimeout(()=>{},60000);
termole.on("resize",e=>termole.set("scrollback.multiplier",e.cols+e.rows));
termole.on("focus",()=>termole.send("A"));
termole.on("focus",()=>termole.send("B"));
termole.bind("F8",()=>termole.send("K"));
