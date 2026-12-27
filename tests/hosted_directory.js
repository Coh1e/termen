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
termole.on("ready", () => expected === 44 ? termole.reload() : checkDirectory());
termole.on("reload", checkDirectory);
