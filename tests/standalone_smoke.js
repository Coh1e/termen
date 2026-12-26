// Keep the marker out of the echoed input, as in the v0.1.1 host probe.
termole.on("ready",()=>{
    const target=termole.getenv("TERMOLE_SMOKE_RESULT");
    if (!target) throw Error("missing test result path");
    termole.send("Write-Output ('termole-' + 'smoke-ok')\r");
    const deadline=Date.now()+30000;
    const timer=setInterval(()=>{
        const text=termole.text("visible");
        if (!text.includes("termole-smoke-ok") && Date.now()<deadline) return;
        clearInterval(timer);
        termole.writeFile(target,text);
        termole.send("exit 0\r");
    },100);
});
