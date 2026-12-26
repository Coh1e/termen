termole.set("regex:first.regex", "id([0-9]+)");
termole.set("regex:second.regex", "name([a-z]+)");
termole.set("key-bindings.regex-copy", ["[first] F1", "[second] F2"]);
termole.on("ready", () => {
    termole.set("key-bindings.regex-copy", ["[first] F3", "[missing] F4"]);
});
