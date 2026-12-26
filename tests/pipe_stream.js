termole.on("ready", () => {
    let previous = "";
    setInterval(() => {
        const status = termole.text("scrollback").includes("diagnostic") ? "Pipe diagnostic" : "Pipe clean";
        if (status !== previous) {
            termole.set("main.title", status);
            previous = status;
        }
    }, 20);
});
