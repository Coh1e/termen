// Keep the marker out of the echoed input, as in the v0.1.1 host probe.
termen.on("ready",()=>{
    const target=termen.getenv("TERMOLE_SMOKE_RESULT");
    if (!target) throw Error("missing test result path");
    termen.send("Write-Output ('termen-' + 'smoke-ok')\r");
    const deadline=Date.now()+30000;
    const timer=setInterval(()=>{
        const text=termen.text("visible");
        if (!text.includes("termen-smoke-ok") && Date.now()<deadline) return;
        clearInterval(timer);
        termen.writeFile(target,text);
        termen.send("exit 0\r");
    },100);
});
