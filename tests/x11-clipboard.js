let phase = 0;
termole.on("bell", async () => {
    const step = phase++;
    if (!step) termole.clipboardWrite("中文 🦀\r\nsecond");
    try {
        const value = await termole.clipboardRead();
        termole.send(step === 1 && value === "中文 🦀\r\nsecond" ? "accepted" : "unexpected");
    } catch {
        termole.send(step === 1 ? "unexpected" : "denied");
    }
});
