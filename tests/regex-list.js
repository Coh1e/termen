termen.set("regex:first.regex", "id([0-9]+)");
termen.set("regex:second.regex", "name([a-z]+)");
termen.set("key-bindings.regex-copy", ["[first] F1", "[second] F2"]);
termen.on("ready", () => {
    termen.set("key-bindings.regex-copy", ["[first] F3", "[missing] F4"]);
});
