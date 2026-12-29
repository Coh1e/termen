termen.set("regex:keep.regex", "item([0-9]+)");
termen.on("ready", () => {
    for (const key of ["regex:new.regex", "regex:keep.regex", "regex:other.unknown"]) {
        try { termen.set(key, "["); } catch (e) { continue; }
        throw Error("accepted invalid setting");
    }
    termen.set("main.title", "valid");
});
