let input = "";
stdin.onData(chunk => input += chunk);
stdin.onEnd(() => {
    const q = JSON.parse(input);
    if (q.type !== "command" || !q.preview.includes("--match-probe") ||
        !q.preview.endsWith('"XY-7"')) exit(1);
    tty.write(q.title + "\r\n" + q.preview);
});
tty.onKey(key => exit(key === "Enter" ? 0 : 1));
