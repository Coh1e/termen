termole.bind("F7",()=>termole.set("scrollback.multiplier",99));
termole.on("focus",()=>{throw Error("discarded listener");});
setInterval(()=>{throw Error("discarded timer");},1);
termole.set("text-bindings.bad","F7");
