termen.bind("F7",()=>termen.set("scrollback.multiplier",99));
termen.on("focus",()=>{throw Error("discarded listener");});
setInterval(()=>{throw Error("discarded timer");},1);
termen.set("text-bindings.bad","F7");
