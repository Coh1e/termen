import "./init.js";
if (!globalThis.loaded) throw Error("missing sibling module");

// The script and the client live in different directories. Only module
// imports are relative to the script. Each client has its own cwd.cmd.
function checkDirectory() {
    const finish = code => termen.send("exit " + code + "\r");
    termen.set("main.working-directory", "../目录 space");
    termen.run(command, first => {
        if (first.code !== 42) return finish(71);
        termen.run(command, second => {
            if (second.code !== 42) return finish(72);
            termen.set("main.working-directory", ".");
            termen.run(command, third => finish(third.code === expected ? expected : 73));
        });
    });
}
// Only the -E client reloads. A failed candidate must leave the original
// timer and shared value intact. Its marker proves evaluation actually ran.
if (expected === 44 && termen.readTextFile("phase") === "reject") {
    termen.writeFile("phase", "rejected");
    throw Error("intentional hosted reload failure");
}
termen.on("ready", () => {
    if (expected !== 44) return checkDirectory();
    termen.sharedSet("before", 44);
    termen.writeFile("phase", "reject");
    const retry = setInterval(() => {
        if (termen.readTextFile("phase") !== "rejected") return;
        clearInterval(retry);
        if (termen.sharedGet("before") !== 44) return termen.send("exit 74\r");
        termen.writeFile("phase", "retry");
        termen.reload();
    }, 25);
    termen.reload();
});
termen.on("reload", () => {
    if (expected !== 44 || termen.readTextFile("phase") !== "retry" ||
        termen.sharedGet("before") !== undefined) return termen.send("exit 75\r");
    termen.writeFile("phase", "committed");
    checkDirectory();
});
