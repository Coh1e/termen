termole.on("blur",()=>{throw Error();});
function rejects(fn) {
    try { fn(); } catch (error) { if (error instanceof TypeError) return; throw error; }
    throw Error("expected TypeError");
}
for (const name of ["","a b","a\0b","bad\ud800",null])
    rejects(()=>termole.registerCommand(name,()=>{}));
rejects(()=>termole.registerCommand("bad",1));
rejects(()=>termole.executeCommand("unknown"));
const id=termole.registerCommand("test.增加",(obj,n)=>{
    termole.off(id);
    termole.registerCommand("test.增加",()=>19);
    return obj.value+n;
});
rejects(()=>termole.registerCommand("test.增加",()=>{}));
termole.registerCommand("fail",()=>{throw TypeError("command failed");});
termole.bind("F8",()=>{
    rejects(()=>termole.executeCommand("fail"));
    termole.set("scrollback.multiplier",termole.executeCommand("test.增加",{value:5},2));
});
for (const key of ["f8","Alt+F4","bad","F8 F9","F9\0","Control+Control+J"])
    rejects(()=>termole.bind(key,()=>{}));
rejects(()=>termole.bind("F7",null));
termole.bind("ISO_Left_Tab",()=>{});
rejects(()=>termole.bind("Shift+Tab",()=>{}));
const paste=termole.bind("Shift+Control+v",()=>{
    termole.off(paste);
    termole.set("scrollback.multiplier",10);
    termole.bind("F9",()=>termole.set("scrollback.multiplier",11));
});
termole.set("key-bindings.clipboard-paste","none");
termole.bind("Shift+Insert",()=>termole.set("main.selection-target","none"));
clearInterval(paste);
for (const name of ["text-bindings.\ud800","environment.bad\udc00"])
    rejects(()=>termole.set(name,"F7"));
termole.set("text-bindings.\\xed\\xa0\\x80\\x00","F6");
termole.set("text-bindings.\ud83d\ude80","F5");
termole.set("text-bindings.hello","F7");
termole.bind("F10",()=>{
    termole.set("text-bindings.hello","none");
    termole.set("text-bindings.other","F10");
});
termole.bind("F11",()=>termole.set("key-bindings.quit","F11"));
const resize=termole.on("resize",()=>{
    termole.off(resize);
    termole.off(skip);
    termole.set("scrollback.multiplier",400);
    throw Error("expected listener error");
});
const skip=termole.on("resize",()=>termole.send("unexpected"));
termole.on("resize",async e=>{
    await 0;
    termole.set("scrollback.multiplier",e.cols+e.rows);
});
termole.on("focus",()=>{
    rejects(()=>termole.bind("Control+Shift+c",()=>{}));
    rejects(()=>termole.bind("F7",()=>{}));
    termole.set("scrollback.multiplier",23);
});
