let phase = 0;
termen.on("bell", async () => {
    const step = phase++;
    if (!step) termen.clipboardWrite("中文 🦀\r\nsecond");
    try {
        const value = await termen.clipboardRead();
        termen.send(step === 1 && value === "中文 🦀\r\nsecond" ? "accepted" : "unexpected");
    } catch {
        termen.send(step === 1 ? "unexpected" : "denied");
    }
});
