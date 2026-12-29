termen.on("reload",()=>termen.set("main.title","new"));
termen.registerCommand("test.增加",async ()=>42);
termen.bind("F8",async ()=>termen.set("scrollback.multiplier",await termen.executeCommand("test.增加")));
