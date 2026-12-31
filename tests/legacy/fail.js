termen.registerCommand("Reject & preserve", () => {
    termen.writeClipboard("partial");
    throw Error("rollback");
});
