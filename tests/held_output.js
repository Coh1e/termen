// Check the view after the process has exited and again on interactive input.
function checkOutput(prefix) {
    if (termole.text("visible").includes("retained-output"))
        termole.set("main.title", prefix + "output");
}
termole.on("ready", () => {
    const timer = setInterval(() => {
        if (!termole.text("visible").includes("retained-output")) return;
        clearInterval(timer);
        setTimeout(() => checkOutput("held-"), 200);
    }, 20);
});
termole.bind("F8", () => checkOutput("interactive-"));
