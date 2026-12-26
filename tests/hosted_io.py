import ctypes as ct
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile
import time

# Inspect only the private Xvfb display. The third window can disappear
# between XQueryTree and XFetchName while cancellation is being observed.
x = ct.CDLL("libX11.so.6")
ptr, xid = ct.c_void_p, ct.c_ulong
x.XOpenDisplay.restype = ptr
x.XDefaultRootWindow.argtypes = [ptr]
x.XDefaultRootWindow.restype = xid
x.XQueryTree.argtypes = [ptr, xid, ptr, ptr, ptr, ptr]
x.XFetchName.argtypes = [ptr, xid, ptr]
x.XFree.argtypes = [ptr]
x.XCloseDisplay.argtypes = [ptr]
ignore = ct.CFUNCTYPE(ct.c_int, ptr, ptr)(lambda _d, _e: 0)
x.XSetErrorHandler(ignore)
display = x.XOpenDisplay(None)
assert display


def titles():
    root, parent, children, count = xid(), xid(), ct.POINTER(xid)(), ct.c_uint()
    assert x.XQueryTree(display, x.XDefaultRootWindow(display), ct.byref(root),
                        ct.byref(parent), ct.byref(children), ct.byref(count))
    names = set()
    for i in range(count.value):
        name = ct.c_char_p()
        if x.XFetchName(display, children[i], ct.byref(name)):
            names.add(name.value)
            x.XFree(name)
    if children:
        x.XFree(children)
    return names


exe = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    (root / "托管 script.js").write_bytes(Path(__file__).with_suffix(".js").read_bytes())
    env = dict(os.environ, XDG_CONFIG_HOME=directory)
    server = sp.Popen([exe, "--server", "--print-pid=1"], cwd=root,
                      env=dict(env, TERMOLE_CLIENT_MARK="server", TERMOLE_SERVER_ONLY="yes"),
                      stdout=sp.PIPE)
    clients = []
    try:
        assert server.stdout.read() == f"{server.pid}\n".encode()
        for i in range(3):
            client = sp.Popen([exe, "--client", str(server.pid), "--pipe", "--stderr",
                               "-T", f"TUI-{i}", "--js", "托管 script.js", "--",
                               f"TUI-{i}", str(37+i)], cwd=root, env=env,
                              stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.PIPE)
            clients.append(client)
            for _ in range(150):
                if f"TUI-{i}".encode() in titles():
                    break
                assert client.poll() is None
                time.sleep(.02)
            else:
                raise AssertionError("missing hosted window")
        work = root / "目录 space"
        work.mkdir()
        (work / "marker").touch()
        external = sp.run([exe, "--client", str(server.pid), "-D", work.name,
                           "--env", "HOSTED_TEST=value", "--", "/bin/sh", "-c",
                           'test -f marker && test "$HOSTED_TEST" = value && '
                           'test "$1" = "中文 space" && exit 19', "test", "中文 space"],
                          env=env, cwd=root, timeout=5)
        assert external.returncode == 19, external.returncode
        prefix = [exe, "--client", str(server.pid)]
        client_env = dict(env, TERMOLE_CLIENT_MARK="第一=one", TERMOLE_OVERRIDE="client",
                          TERMOLE_EMPTY="not-empty")
        client_env.pop("TERMOLE_SERVER_ONLY", None)
        sp.run(prefix + ["--no-wait", "-E", "-D", work.name, "--", "/bin/sh", "-c",
                         'while ! test -f gate; do sleep .03; done; echo "$TERMOLE_CLIENT_MARK" > finished; exit 42'],
               cwd=root, env=client_env, timeout=4, check=True)
        (root / "settings.toml").write_text(
            "[environment]\nTERMOLE_OVERRIDE='config'\nTERMOLE_FROM_SCRIPT='base'\nTERMOLE_FROM_CLI='base'\n"
            "TERMOLE_EMPTY=''\nTERMOLE_VALUE='中文=a=b'\n")
        (root / "settings.js").write_text(
            "termole.set('environment.TERMOLE_FROM_SCRIPT','script');"
            "termole.set('environment.TERMOLE_FROM_CLI','script');")
        client_env["TERMOLE_CLIENT_MARK"] = "second"
        for flags, expected in [(["--client-environment"], "second|absent"), ([], "server|yes")]:
            probe = sp.run(prefix + flags + ["-c", "settings.toml", "--script", "settings.js",
                           "--env", "TERMOLE_FROM_CLI=cli",
                           "--", "/bin/sh", "-c",
                           'test "$TERMOLE_FROM_CLI" = cli || exit 50; '
                           'test "$TERMOLE_OVERRIDE|$TERMOLE_FROM_SCRIPT|${TERMOLE_EMPTY-unset}|$TERMOLE_VALUE" '
                           '= "config|script||中文=a=b" || exit 51; '
                           'test "$TERMOLE_CLIENT_MARK|${TERMOLE_SERVER_ONLY-absent}" = "$1" || exit 52; exit 37',
                           "test", expected], cwd=root, env=client_env, timeout=5)
            assert probe.returncode == 37, (flags, probe.returncode)
        (work / "gate").touch()
        for _ in range(150):
            if (work / "finished").exists() and (work / "finished").read_text().strip() == "第一=one":
                break
            time.sleep(.03)
        else:
            raise AssertionError("detached process lost")
        for bad in (["-N", "--", "missing-termole-18b77"],
                    ["--pipe", "-N", "--", "/bin/true"]):
            assert sp.run(prefix + bad, cwd=root, env=env, timeout=3).returncode != 0
        clients[2].kill()
        clients[2].wait()
        for _ in range(100):
            if b"TUI-2" not in titles():
                break
            time.sleep(.02)
        else:
            raise AssertionError("orphan window")
        for i in (1, 0):
            payload = b"a"*16383 + f"中文🙂{i}".encode() + b"b"*50000
            out, err = clients[i].communicate(payload, timeout=6)
            assert clients[i].returncode == 37+i, (i, clients[i].returncode, err)
            assert out == f"TUI-{i}:".encode()+payload, (i, len(out))
            assert err == f"error-TUI-{i}".encode()
    finally:
        for client in clients:
            if client.poll() is None:
                client.kill()
            client.wait()
        server.terminate()
        server.wait(timeout=4)
        x.XCloseDisplay(display)
