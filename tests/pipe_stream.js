termen.on("ready", () => {
    let previous = "";
    setInterval(() => {
        const status = termen.text("scrollback").includes("diagnostic") ? "Pipe diagnostic" : "Pipe clean";
        if (status !== previous) {
            termen.set("main.title", status);
            previous = status;
        }
    }, 20);
});
