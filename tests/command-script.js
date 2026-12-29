if (termole !== termen) throw Error("legacy host alias");
termen.on("blur",()=>{throw Error();});
function rejects(fn) {
    try { fn(); } catch (error) { if (error instanceof TypeError) return; throw error; }
    throw Error("expected TypeError");
}
for (const name of ["","a b","a\0b","bad\ud800",null])
    rejects(()=>termen.registerCommand(name,()=>{}));
rejects(()=>termen.registerCommand("bad",1));
rejects(()=>termen.executeCommand("unknown"));
const id=termen.registerCommand("test.增加",(obj,n)=>{
    termen.off(id);
    termen.registerCommand("test.增加",()=>19);
    return obj.value+n;
});
rejects(()=>termen.registerCommand("test.增加",()=>{}));
termen.registerCommand("fail",()=>{throw TypeError("command failed");});
termen.bind("F8",()=>{
    rejects(()=>termen.executeCommand("fail"));
    termen.set("scrollback.multiplier",termen.executeCommand("test.增加",{value:5},2));
});
for (const key of ["f8","Alt+F4","bad","F8 F9","F9\0","Control+Control+J"])
    rejects(()=>termen.bind(key,()=>{}));
rejects(()=>termen.bind("F7",null));
termen.bind("ISO_Left_Tab",()=>{});
rejects(()=>termen.bind("Shift+Tab",()=>{}));
const paste=termen.bind("Shift+Control+v",()=>{
    termen.off(paste);
    termen.set("scrollback.multiplier",10);
    termen.bind("F9",()=>termen.set("scrollback.multiplier",11));
});
termen.set("key-bindings.clipboard-paste","none");
termen.bind("Shift+Insert",()=>termen.set("main.selection-target","none"));
clearInterval(paste);
for (const name of ["text-bindings.\ud800","environment.bad\udc00"])
    rejects(()=>termen.set(name,"F7"));
termen.set("text-bindings.\\xed\\xa0\\x80\\x00","F6");
termen.set("text-bindings.\ud83d\ude80","F5");
termen.set("text-bindings.hello","F7");
termen.bind("F10",()=>{
    termen.set("text-bindings.hello","none");
    termen.set("text-bindings.other","F10");
});
termen.bind("F11",()=>termen.set("key-bindings.quit","F11"));
const resize=termen.on("resize",()=>{
    termen.off(resize);
    termen.off(skip);
    termen.set("scrollback.multiplier",400);
    throw Error("expected listener error");
});
const skip=termen.on("resize",()=>termen.send("unexpected"));
termen.on("resize",async e=>{
    await 0;
    termen.set("scrollback.multiplier",e.cols+e.rows);
});
termen.on("focus",()=>{
    rejects(()=>termen.bind("Control+Shift+c",()=>{}));
    rejects(()=>termen.bind("F7",()=>{}));
    termen.set("scrollback.multiplier",23);
});
