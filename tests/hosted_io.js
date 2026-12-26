globalThis.token = args[0];
let text = "";
tty.write("Private display " + token);
stdin.onData(chunk => { text += chunk; });
stdin.onEnd(() => {
    stderr.write("error-" + token);
    stdout.write(token + ":" + text);
    exit(Number(args[1]));
});
