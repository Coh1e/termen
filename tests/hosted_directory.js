import "./init.js";
if (!globalThis.loaded) throw Error("missing sibling module");

// The script and the client live in different directories. Only module
// imports are relative to the script. Each client has its own cwd.cmd.
function checkDirectory() {
    const finish = code => termole.send("exit " + code + "\r");
    termole.set("main.working-directory", "../目录 space");
    termole.run(command, first => {
        if (first.code !== 42) return finish(71);
        termole.run(command, second => {
            if (second.code !== 42) return finish(72);
            termole.set("main.working-directory", ".");
            termole.run(command, third => finish(third.code === expected ? expected : 73));
        });
    });
}
// Only the -E client reloads. A failed candidate must leave the original
// timer and shared value intact. Its marker proves evaluation actually ran.
if (expected === 44 && termole.readTextFile("phase") === "reject") {
    termole.writeFile("phase", "rejected");
    throw Error("intentional hosted reload failure");
}
termole.on("ready", () => {
    if (expected !== 44) return checkDirectory();
    termole.sharedSet("before", 44);
    termole.writeFile("phase", "reject");
    const retry = setInterval(() => {
        if (termole.readTextFile("phase") !== "rejected") return;
        clearInterval(retry);
        if (termole.sharedGet("before") !== 44) return termole.send("exit 74\r");
        termole.writeFile("phase", "retry");
        termole.reload();
    }, 25);
    termole.reload();
});
termole.on("reload", () => {
    if (expected !== 44 || termole.readTextFile("phase") !== "retry" ||
        termole.sharedGet("before") !== undefined) return termole.send("exit 75\r");
    termole.writeFile("phase", "committed");
    checkDirectory();
});
