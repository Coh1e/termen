termole.set("regex:keep.regex", "item([0-9]+)");
termole.on("ready", () => {
    for (const key of ["regex:new.regex", "regex:keep.regex", "regex:other.unknown"]) {
        try { termole.set(key, "["); } catch (e) { continue; }
        throw Error("accepted invalid setting");
    }
    termole.set("main.title", "valid");
});
