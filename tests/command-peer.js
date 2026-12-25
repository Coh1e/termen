termole.on("reload",()=>termole.set("main.title","new"));
termole.registerCommand("test.增加",async ()=>42);
termole.bind("F8",async ()=>termole.set("scrollback.multiplier",await termole.executeCommand("test.增加")));
