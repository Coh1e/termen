// Check the view after the process has exited and again on interactive input.
function checkOutput(prefix) {
    if (termen.text("visible").includes("retained-output"))
        termen.set("main.title", prefix + "output");
}
termen.on("ready", () => {
    const timer = setInterval(() => {
        if (!termen.text("visible").includes("retained-output")) return;
        clearInterval(timer);
        setTimeout(() => checkOutput("held-"), 200);
    }, 20);
});
termen.bind("F8", () => checkOutput("interactive-"));
