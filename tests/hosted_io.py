import ctypes as ct
import os
import json
import select
import signal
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


def alive(pid):
    try:
        return Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[0] != "Z"
    # A process reaped before open yields ENOENT, between open and read ESRCH.
    except (FileNotFoundError, ProcessLookupError):
        return False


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


def check_spawn(root, env, server):
    # Match hosted.zig checkSpawnKeys with a child that reports its parent PID.
    probe = Path(sys.argv[2]).resolve()
    initial, reported = root / "spawn-src", root / "spawn-tests"
    initial.mkdir()
    reported.mkdir()
    shell = root / "spawn-child"
    shell.write_text('#!/bin/sh\necho "$PPID" > owner\nprintf "\\033]2;%s\\007" "${PWD##*/}"\nexec sleep 30\n')
    shell.chmod(0o700)

    def wait_title(title, present=True):
        for _ in range(250):
            if (title.encode() in titles()) == present:
                return
            time.sleep(.02)
        raise AssertionError((title, present, titles()))

    for hosted in (False, True):
        target = reported if hosted else initial
        args = [exe, "--client", str(server.pid)] if hosted else [exe]
        report = f"\\033]7;file://{reported}\\007" if hosted else ""
        child = sp.Popen(args + ["-D", initial, "-o", f"shell=exec '{shell}'",
                                "-o", "key-bindings.spawn-terminal=F6", "-o", "key-bindings.quit=F8",
                                "--", "/bin/sh", "-c", f"printf '{report}\\033]2;spawn-source-ready\\007'; exec sleep 30"],
                         cwd=root, env=env)
        try:
            def key(title, name):
                return sp.check_output([probe, "--shortcut", str(server.pid if hosted else child.pid), title, name],
                                       env=env, timeout=3)
            wait_title("spawn-source-ready")
            parent = key("spawn-source-ready", "F6")
            wait_title(target.name)
            owner = int((target / "owner").read_text())
            assert owner != child.pid and (owner == server.pid) == hosted, (hosted, owner, server.pid)
            assert key(target.name, "F8") != parent
            wait_title(target.name, False)
            assert child.poll() is None and key("spawn-source-ready", "F8") == parent
            child.wait(timeout=5)
            wait_title("spawn-source-ready", False)
            assert server.poll() is None
        finally:
            if child.poll() is None:
                child.kill()
                child.wait()


def check_manual_examples(root, env, server):
    def run(*args, data=b""):
        return sp.run([exe, *args], cwd=root, env=env, input=data, capture_output=True,
                      check=True, timeout=8)

    assert run("cli", "list", "--server", str(server.pid)).stdout == b"[]\n"
    assert b"configuration valid" in run("-C", "-d", "info", "-o", "locked-title=true").stderr
    assert run("-D", "/tmp", "--pipe", "--", "pwd").stdout == b"/tmp\n"
    assert run("--pipe", "--", "cat", data=b"hello\n").stdout == b"hello\n"
    diagnostic = run("--pipe", "--stderr", "--", "sh", "-c", "echo diagnostic >&2")
    assert diagnostic.stderr == b"diagnostic\n" and not diagnostic.stdout
    (root / "show.lua").write_text("local t=require('termen') t.stdout.write(t.app.args()[1]) t.app.exit(0)")
    assert run("--pipe", "--lua", "./show.lua", "--", "--help").stdout == b"--help"

    # Hold the shared window alive until both queries and reload have completed.
    config = root / "manual.lua"
    config.write_text("return { main = { locked_title = true } }")
    with sp.Popen([exe, "--share", "-c", config, "--pipe", "--", "sh", "-c",
                   'read start; "$1" cli info --current; read stop', "sh", exe],
                  cwd=root, env=env, stdin=sp.PIPE, stdout=sp.PIPE) as host:
        try:
            pid = str(host.pid)
            for _ in range(150):
                result = sp.run([exe, "cli", "list", "--server", pid], cwd=root, env=env,
                                timeout=3, capture_output=True)
                if result.returncode == 0:
                    break
                assert host.poll() is None
                time.sleep(.02)
            result.check_returncode()
            session, = json.loads(result.stdout)
            assert session["pipe"] is True
            assert json.loads(run("cli", "info", "--server", pid, "--id", session["id"]).stdout) == session
            run("reload", pid)
            out, _ = host.communicate(b"start\nstop\n", timeout=6)
            assert host.returncode == 0 and json.loads(out) == session
        finally:
            if host.poll() is None:
                host.kill()


def check_hold(root, env, server):
    probe = Path(sys.argv[2]).resolve()
    script = Path(__file__).with_name("held_output.lua").resolve()
    for hosted in (False, True):
        base = [exe, "--client", str(server.pid)] if hosted else [exe]
        for bad in (["-H", "--pipe", "--", "/bin/true"], ["--pipe", "--hold", "--", "/bin/true"],
                    ["--hold", "--lua", "missing.lua"], ["-H", "--check-config"]):
            result = sp.run(base + bad, cwd=root, env=env, timeout=3, stderr=sp.PIPE)
            assert result.returncode == 2, (bad, result)
        # The ready file establishes that the child has installed its handler.
        # Explicit exit 129 must remain distinguishable from death by SIGHUP.
        for result in (1, 47, 129, 0):
            name = f"hangup-{hosted}-{result}"
            ready = root / name
            handler = "signal.SIG_DFL" if result == 1 else f"lambda *_: sys.exit({result})"
            program = (f"import signal, sys; signal.signal(signal.SIGHUP, {handler}); "
                       f"open('{name}', 'w').close(); signal.pause()")
            args = base + ["-T", name, "-o", "locked-title=true", "-o", "key-bindings.quit=F9",
                           "--", sys.executable, "-c", program]
            child = sp.Popen(args, cwd=root, env=env)
            try:
                for _ in range(150):
                    if ready.exists() and name.encode() in titles():
                        break
                    time.sleep(.02)
                assert ready.exists(), (hosted, name, child.poll())
                sp.check_call([probe, "--shortcut", str(server.pid if hosted else child.pid), name,
                               "close" if result in (0, 129) else "F9"],
                              env=env, timeout=3, stdout=sp.DEVNULL)
                assert child.wait(timeout=3) == result, (name, child.returncode)
            finally:
                if child.poll() is None:
                    child.kill()
                    child.wait()
        for status in (0, 47):
            args = base + ["-H" if status else "--hold", "-o", "locked-title=true",
                           "-o", "key-bindings.quit=F9", "-c", script,
                           "--", "/bin/sh", "-c", f"echo retained-output; exit {status}"]
            child = sp.Popen(args, cwd=root, env=env)
            try:
                for phase, key in (("held", "F8"), ("interactive", "F9")):
                    name = f"{phase}-output"
                    for _ in range(150):
                        if name.encode() in titles() or child.poll() is not None:
                            break
                        time.sleep(.02)
                    assert name.encode() in titles(), (name, hosted, child.poll(), titles())
                    sp.check_call([probe, "--shortcut", str(server.pid if hosted else child.pid), name, key],
                                  env=env, timeout=3, stdout=sp.DEVNULL)
                assert child.wait(timeout=3) == status
            finally:
                if child.poll() is None:
                    child.kill()
                    child.wait()


def check_reload(root, env, server):
    pid = str(server.pid)

    def reload_pid(code, message=b""):
        result = sp.run([exe, "reload", pid], cwd=root, env=env, stderr=sp.PIPE, timeout=12)
        expected = b"termen: " + message + b"\n" if message else b""
        assert result.returncode == code and result.stderr == expected, result

    def diagnostic(index, expected):
        stream = clients[index].stderr
        assert select.select([stream], [], [], 3)[0], expected
        line = stream.readline()
        if expected != "FontMetrics":
            assert line.startswith(b"termen: Lua:") and expected.encode() in line, line
        else:
            assert line == f"termen: reload failed ({expected})\n".encode(), (expected, line)

    def config(key, version):
        label = "awaiting-peer" if key == "b" else f"atomic-{key}-{version}"
        (root / (key + "-settings.lua")).write_text(
            f"return {{font='monospace:pixelsize={14 + version * 2}',locked_title=true,title='{label}'}}")

    def shortcut(title, key):
        return sp.check_output([Path(sys.argv[2]).resolve(), "--shortcut", pid, title, key],
                               env=env, timeout=5).strip()

    def wait_writer(title):
        for _ in range(200):
            if title.encode() in titles():
                return
            time.sleep(.01)
        raise AssertionError((title, titles()))

    def wait_titles(version):
        wanted = {f"atomic-{key}-{version}".encode() for key in "ab"}
        for _ in range(200):
            if wanted <= titles():
                return
            time.sleep(.01)
        raise AssertionError((wanted, titles()))

    clients = []
    try:
        reload_pid(1, b"WindowNotFound")
        for key in ("", "a", "b"):
            args = [exe, "--client", pid]
            if key:
                config(key, 1)
                script = Path(__file__).with_name("hosted_shared.lua").read_text(encoding="utf-8")
                writer = "true" if key == "a" else "false"
                (root / (key + ".lua")).write_text(
                    f"local writer,prefix={writer},'atomic-b-';\n" + script, encoding="utf-8")
                args += ["-c", key + ".lua"]
            clients.append(sp.Popen(args + ["--", "/bin/sh", "-c",
                "touch reload-ready; while [ ! -f end-reload ]; do sleep .05; done; exit 47"],
                cwd=root, env=env, stderr=sp.PIPE))
            if not key:
                for _ in range(200):
                    if (root / "reload-ready").exists():
                        break
                    time.sleep(.01)
                reload_pid(1, b"NoConfigSource")
        wait_titles(1)
        for bad in "ab":
            config("a", 2)
            config("b", 2)
            (root / (bad + "-settings.lua")).write_text("[main")
            reload_pid(1, b"ReloadFailed")
            diagnostic(1 if bad == "a" else 2, "unexpected symbol")
            wait_titles(1)
        (root / "b-settings.lua").write_text("return { main = { unknown_key = true } }")
        reload_pid(1, b"ReloadFailed")
        diagnostic(2, "main.unknown-key")
        (root / "b-settings.lua").write_text("return { url = { launch = 'invalid.exe' } }")
        reload_pid(1, b"ReloadFailed")
        diagnostic(2, "url.launch")
        wait_titles(1)
        (root / "b-settings.lua").write_text("return { main = { letter_spacing = 32767 } }")
        reload_pid(1, b"ReloadFailed")
        diagnostic(2, "FontMetrics")
        wait_titles(1)
        config("b", 2)
        handle = shortcut("atomic-a-1", "id")
        writer_path = root / "a.lua"
        original = writer_path.read_bytes()
        cases = Path(__file__).with_name("hosted_rejections.txt").read_text(encoding="utf-8")
        for case in cases.splitlines():
            reason, candidate = case.split("|", 1)
            writer_path.write_text(candidate, encoding="utf-8")
            reload_pid(1, b"ReloadFailed")
            diagnostic(1, reason)
            wait_titles(1)
        writer_path.write_bytes(original)
        assert shortcut("atomic-a-1", "F8") == handle
        active = "atomic-b-resumed-1"
        wait_writer(active)
        assert shortcut(active, "F7") == handle
        errors = clients[1].stderr
        assert select.select([errors], [], [], 4)[0], "F7 timeout diagnostic missing"
        assert b"Lua execution timed out" in errors.readline()
        assert b"atomic-b-1" in titles()
        resume = Path(__file__).with_name("hosted_resume.lua").resolve()
        result = sp.run([exe, "--client", pid, "-c", resume, "--", "/bin/sh"],
                        cwd=root, env=env, timeout=5)
        assert result.returncode == 48, result
        assert shortcut(active, "F9") == handle
        wait_writer("atomic-b-peer-4")
        reload_pid(0)
        wait_titles(2)
        assert shortcut("atomic-a-2", "id") == handle
        assert all(client.poll() is None for client in clients)
        (root / "end-reload").touch()
        for client in clients:
            assert client.wait(timeout=5) == 47
    finally:
        for client in clients:
            if client.poll() is None:
                client.kill()
                client.wait()


def check_controller(root, env, server):
    script = Path(__file__).with_name("hosted_controller.lua").resolve()
    base = [exe, "--client", str(server.pid)]
    (root / "peer-dir").mkdir()
    children = []
    try:
        shell = sp.Popen(base + ["-D", "peer-dir", "-o", "environment.TERMOLE_CHILD_MARK=from-peer",
                         "--", "/bin/sh", "-c", "printf 'HOSTED\\nSECOND\\n'; read line; "
                         'test "$line" = ok && exit 43; exit 77'], cwd=root, env=env)
        children.append(shell)
        pipe = sp.Popen(base + ["--pipe", "--", "/bin/sleep", "30"], cwd=root, env=env,
                        stdin=sp.PIPE, stdout=sp.PIPE)
        children.append(pipe)
        controller = sp.Popen(base + ["-c", script, "--", "/bin/sh"], cwd=root, env=env,
                              stderr=sp.PIPE)
        children.append(controller)
        _, errors = controller.communicate(timeout=8)
        assert controller.returncode == 38 and not errors, (controller.returncode, errors)
        assert shell.wait(timeout=2) == 43
        assert pipe.wait(timeout=2) == 130
        assert server.poll() is None
        print("controller selected peer, launched child, closed pipe and child, shell=43 pipe=130")
    finally:
        for child in children:
            if child.poll() is None:
                child.kill()
                child.wait()


def check_session_modes(root, env, server):
    # With no WM in Xvfb, observe the EWMH request sent to the root.
    class Message(ct.Structure):
        _fields_ = [("type", ct.c_int), ("serial", xid), ("send", ct.c_int),
                    ("display", ptr), ("window", xid), ("atom", xid),
                    ("format", ct.c_int), ("data", ct.c_long * 5)]

    x.XSelectInput.argtypes = [ptr, xid, ct.c_long]
    x.XInternAtom.argtypes = [ptr, ct.c_char_p, ct.c_int]
    x.XInternAtom.restype = xid
    x.XCheckTypedEvent.argtypes = [ptr, ct.c_int, ptr]
    root_window = x.XDefaultRootWindow(display)
    x.XSelectInput(display, root_window, 1 << 19)  # SubstructureNotifyMask
    state, horizontal, vertical = [x.XInternAtom(display, name, 0) for name in (
        b"_NET_WM_STATE", b"_NET_WM_STATE_MAXIMIZED_HORZ", b"_NET_WM_STATE_MAXIMIZED_VERT")]
    script = Path(__file__).with_name("hosted_sessions.lua").resolve()
    base = [exe, "--client", str(server.pid)]
    peer = sp.Popen(base + ["-T", "peer-check", "-o", "locked-title=true", "--", "/bin/sh", "-c",
                            "while [ ! -f release-peer ]; do sleep .05; done; exit 39"], cwd=root, env=env)
    controller = stream = None
    try:
        stream = sp.Popen(base + ["--pipe", "--", "/bin/sh", "-c", "cat; exit 37"],
                          cwd=root, env=env, stdin=sp.PIPE, stdout=sp.PIPE)
        controller = sp.Popen(base + ["-c", script, "--", "/bin/sh"], cwd=root, env=env)
        buf = (ct.c_long * 24)()
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            if not x.XCheckTypedEvent(display, 33, ct.byref(buf)):  # ClientMessage
                time.sleep(.01)
                continue
            msg = Message.from_buffer(buf)
            if msg.atom != state or msg.format != 32 or msg.data[0] != 1:
                continue
            assert list(msg.data[1:3]) == [horizontal, vertical]
            name = ct.c_char_p()
            assert x.XFetchName(display, msg.window, ct.byref(name))
            try:
                assert name.value == b"peer-check", name.value
            finally:
                x.XFree(name)
            break
        else:
            raise AssertionError("no maximize request for hosted peer")
        assert stream.communicate(b"finish\n", timeout=5)[0] == b"finish\n"
        assert stream.returncode == 37 and peer.poll() is None and controller.poll() is None
        (root / "release-peer").touch()
        assert peer.wait(timeout=5) == 39
        assert controller.wait(timeout=5) == 38
        print("controller verified shell and pipe snapshots, pipe 37, shell 39, retired IDs rejected")
    finally:
        x.XSelectInput(display, root_window, 0)
        for process in (controller, peer, stream):
            if process and process.poll() is None:
                process.kill()
                process.wait()


exe = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as directory:
    root = Path(directory)
    (root / "托管 script.lua").write_bytes(Path(__file__).with_suffix(".lua").read_bytes())
    env = dict(os.environ, XDG_CONFIG_HOME=directory)
    server = sp.Popen([exe, "--server", "--print-pid=1"], cwd=root,
                      env=dict(env, TERMOLE_CLIENT_MARK="server", TERMOLE_SERVER_ONLY="yes"),
                      stdout=sp.PIPE)
    clients = []
    try:
        assert server.stdout.read() == f"{server.pid}\n".encode()
        first = sp.run([exe, "--client", str(server.pid), "--", "/bin/sh", "-c", "exit 19"],
                       cwd=root, env=env, timeout=10)
        assert first.returncode == 19 and server.poll() is None
        check_manual_examples(root, env, server)
        check_reload(root, env, server)
        check_hold(root, env, server)
        check_spawn(root, env, server)
        check_session_modes(root, env, server)
        check_controller(root, env, server)
        # -E forwards the client's environment only to the child.
        profile = root / "termen" / "init.lua"
        profile.parent.mkdir()
        profile.write_text("return { main = { locked_title = true, title = 'discovery-active' } }")
        other = root / "client"
        (other / "termen").mkdir(parents=True)
        (other / "termen" / "init.lua").write_text("broken = [")
        discovery = sp.Popen([exe, "--client", str(server.pid), "-E", "--", "/bin/sh", "-c",
                              'test "$XDG_CONFIG_HOME" = "$PWD/client" || exit 51; '
                              'while ! test -e discovered; do sleep .03; done; exit 37'],
                             cwd=root, env=dict(env, XDG_CONFIG_HOME=str(other)))
        clients.append(discovery)
        for _ in range(200):
            if b"discovery-active" in titles() or discovery.poll() is not None:
                break
            time.sleep(.02)
        assert b"discovery-active" in titles()
        def discovery_id(title):
            return sp.check_output([Path(sys.argv[2]).resolve(), "--shortcut", str(server.pid), title, "id"],
                                   env=env, timeout=3)

        window = discovery_id("discovery-active")
        profile.unlink()
        result = sp.run([exe, "reload", str(server.pid)], cwd=root, env=env, stderr=sp.PIPE, timeout=12)
        assert result.returncode == 1 and result.stderr == b"termen: ReloadFailed\n", result
        assert window and discovery_id("discovery-active") == window
        profile.write_text("return { main = { locked_title = true, title = 'discovery-updated' } }")
        result = sp.run([exe, "reload", str(server.pid)], cwd=root, env=env, stderr=sp.PIPE, timeout=12)
        assert result.returncode == 0 and not result.stderr, result
        assert discovery_id("discovery-updated") == window
        (root / "discovered").touch()
        assert discovery.wait(timeout=5) == 37
        clients.remove(discovery)
        profile.unlink()
        (root / "gate.lua").write_bytes(Path(__file__).with_name("hosted_gate.lua").read_bytes())
        (root / "release").write_text("wait")
        with sp.Popen([exe, "--client", str(server.pid), "-c", "gate.lua",
                       "--", "/usr/bin/touch", "orphan"], cwd=root, env=env) as pending:
            for _ in range(200):
                if (root / "waiting").exists():
                    break
                time.sleep(.01)
            assert (root / "waiting").exists() and pending.poll() is None
            sibling = sp.run([exe, "--client", str(server.pid), "--", "/bin/sh", "-c", "exit 23"],
                             cwd=root, env=env, timeout=3)
            assert sibling.returncode == 23 and pending.poll() is None
            pending.kill()
            pending.wait(timeout=2)
            (root / "release").write_text("go")
            for _ in range(200):
                if (root / "released").exists():
                    break
                time.sleep(.01)
            assert (root / "released").exists()
        # Stop a standalone --pipe launch inside configuration, before fork.
        startup = root / "startup"
        startup.mkdir()
        (startup / "gate.lua").write_bytes((root / "gate.lua").read_bytes())
        (startup / "release").write_text("wait")
        launcher = """
import subprocess as sp, sys
with open("startup.log", "wb") as log:
    p = sp.Popen(sys.argv[1:], stdin=sp.PIPE, stdout=sp.PIPE, stderr=log)
print(p.pid, flush=True)
sys.exit(12 if input() == 'exit' else 13)
"""
        with sp.Popen([sys.executable, "-c", launcher, exe, "-dinfo", "--pipe", "-c", "gate.lua",
                       "--", "/usr/bin/touch", "abandoned"], cwd=startup, env=env,
                      stdin=sp.PIPE, stdout=sp.PIPE) as caller:
            assert select.select([caller.stdout], [], [], 4)[0]
            pending_pid = int(caller.stdout.readline())
            for _ in range(200):
                if (startup / "waiting").exists():
                    break
                time.sleep(.01)
            assert (startup / "waiting").exists() and alive(pending_pid)
            caller.stdin.write(b"exit\n")
            caller.stdin.flush()
            assert caller.wait(timeout=2) == 12
            (startup / "release").write_text("go")
            for _ in range(250):
                if not alive(pending_pid):
                    break
                time.sleep(.02)
            assert (startup / "released").exists() and not alive(pending_pid)
            assert b"pipe started" not in (startup / "startup.log").read_bytes()
            assert not (startup / "abandoned").exists(), "command started after caller exit"
        probe = Path(sys.argv[2]).resolve()
        (root / "geometry.lua").write_text(
            "return { main = { initial_window_size_pixels = '643x359', initial_window_mode = 'windowed' } }")
        for hosted in (False, True):
            for pipe in (False, True):
                for mode, flags in [
                    ("normal", []),
                    ("maximized", ["-w", "671x373", "-F", "--maximized"]),
                    ("fullscreen", ["--window-size-pixels=671x373", "-m", "--fullscreen"]),
                ]:
                    title = f"geometry-{hosted}-{pipe}-{mode}"
                    args = [exe] + (["--client", str(server.pid)] if hosted else [])
                    args += ["-c", "geometry.lua", "-T", title, "-o", "locked-title=true"] + flags
                    option = {"normal": "-a", "maximized": "--app-id", "fullscreen": "--class"}[mode]
                    if pipe and option != "-a":
                        args.append(option + "=Termen.Geometry")
                    else:
                        args += [option, "Termen.Geometry"]
                    if pipe:
                        args.append("--pipe")
                    args += ["--", "/bin/sh", "-c", 'while ! test -e "$1"; do sleep .03; done; exit 37',
                             "geometry", title]
                    session = sp.Popen(args, cwd=root, env=env, stdin=sp.PIPE, stdout=sp.PIPE)
                    clients.append(session)
                    sp.run([probe, "--geometry", title, mode], env=env, check=True, timeout=5)
                    if mode == "normal" and not pipe:
                        owner = str(server.pid if hosted else session.pid)
                        query = [probe, "--shortcut", owner, title, "identity"]
                        before = sp.check_output(query, env=env, timeout=3)
                        sp.run([exe, "reload", owner], cwd=root, env=env, check=True, timeout=10)
                        assert before and sp.check_output(query, env=env, timeout=3) == before
                    (root / title).touch()
                    assert session.wait(timeout=5) == 37
                    clients.remove(session)
                    session.stdin.close()
                    session.stdout.close()
                    assert title.encode() not in titles()
        title = f"IPC-{server.pid}"
        (root / "visual.lua").write_text("return {  }", encoding="utf-8")
        visual = sp.Popen([exe, "--client", str(server.pid), "-c", "visual.lua", "-T", title, "-W", "80x24",
                           "--", probe, "--child"], cwd=root, env=env)
        try:
            sp.run([probe, str(server.pid), title], env=env, check=True, timeout=9)
            assert visual.wait(timeout=5) == 7
        finally:
            if visual.poll() is None:
                visual.kill()
            visual.wait()
        assert not (root / "orphan").exists(), "command started after client disconnect"
        for i in range(3):
            client = sp.Popen([exe, "--client", str(server.pid), "--pipe", "--stderr",
                               "-T", f"TUI-{i}", "--lua", "托管 script.lua", "--",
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
        # Diagnostics must reach this client while stdin is still open.
        timed = sp.Popen([exe, "--client", str(server.pid), "-o", "tweak.render-timer=both",
                          "--pipe", "--", "/bin/sh", "-c", "cat; exit 39"],
                         cwd=root, env=env, stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.PIPE)
        clients.append(timed)
        assert select.select([timed.stderr], [], [], 4)[0], "no live frame timing"
        assert timed.stderr.readline().startswith(b"termen: frame rendered in ")
        out, err = timed.communicate(b"\x00\xffraw", timeout=4)
        assert timed.returncode == 39 and out == b"\x00\xffraw"
        assert all(line.startswith(b"termen: frame rendered in ") for line in err.splitlines())
        work = root / "目录 space"
        work.mkdir()
        (work / "marker").touch()
        login = Path(sys.argv[5]).resolve() if len(sys.argv) > 5 else probe.with_name("login probe")
        (work / "login.lua").write_text("return { main = { login_shell = true } }")
        for flags, expected in [([], "regular"), (["-c", "login.lua"], "login"),
                                (["-L"], "login"), (["--login-shell"], "login"),
                                (["--login-shell", "--pipe"], "regular")]:
            output = work / "login.result"
            output.write_text("missing")
            separator = "-e" if "-L" in flags else "--"
            result = sp.run([exe, "--client", str(server.pid), "--env", f"TERMOLE_TEST_IMAGE={login}",
                             *flags, separator, login, "中文 a", "", 'a"b', "tail\\"],
                            cwd=work, env=env, input=b"", capture_output=True, timeout=5)
            assert result.returncode == 0 and output.read_text() == expected, (
                flags, result.returncode, output.read_text(), result.stderr)
        (work / "配置=a.lua").write_text("return { environment = { TERMOLE_PATH_MARK = 'config' } }")
        (work / "sub=dir").mkdir()
        (work / "sub=dir" / "inside").touch()
        (work / "relative.lua").write_text("return { main = { working_directory = 'sub=dir' } }")
        for options, marker in [([], "marker"), (["-c", "relative.lua"], "inside"),
                                (["--override=working-directory=sub=dir"], "inside")]:
            result = sp.run([exe, "--client", str(server.pid), *options, "--", "/bin/sh", "-c",
                             'test -f "$1" && exit 39; exit 52', "probe", marker],
                            cwd=work, env=env, capture_output=True, timeout=5)
            assert result.returncode == 39, (options, result.returncode, result.stderr)
        for hosted in (False, True):
            prefix = [exe] + (["--client", str(server.pid)] if hosted else [])
            result = sp.run(prefix + ["--config=配置=a.lua", "--working-directory=sub=dir",
                                      "--override=term=overridden", "--term=term-client",
                                      "--", "/bin/sh", "-c",
                                      'test -f inside && test "$TERM" = term-client && '
                                      'test "$TERMOLE_PATH_MARK" = config && exit 38; exit 51'],
                            cwd=work, env=env, capture_output=True, timeout=5)
            assert result.returncode == 38, (hosted, result.returncode, result.stderr)
        checked = sp.run([exe, "-dinfo", "-C", "-o", "title=1024", "--override=locked-title=true"],
                         cwd=root, env=env, capture_output=True, timeout=3)
        assert checked.returncode == 0 and checked.stderr == b"termen: configuration valid\n" and not checked.stdout
        for flag in ("--log-colorize=auto","-lnever","--log-colorize=always"):
            check = sp.run([exe, "-C", "-dinfo", flag], cwd=root, env=dict(env,NO_COLOR="1"),
                           capture_output=True, timeout=3, check=True)
            label = b"\033[36mtermen:\033[0m" if flag.endswith("always") else b"termen:"
            assert check.stderr == label + b" configuration valid\n" and not check.stdout
        (root / "broken.lua").write_text("[main")
        for flags in (("-lnever", "-lalways"), ("-lalways", "-l"), ("-lalways", "-lnever")):
            bad = sp.run([exe, "-C", "-c", "broken.lua", "-derror", *flags],
                         cwd=root, env=env, capture_output=True, timeout=3)
            assert bad.returncode == 230 and not bad.stdout
            prefix = b"\033[31mtermen:\033[0m " if flags[-1] == "-lalways" else b"termen: "
            assert bad.stderr.startswith(prefix + b"Lua: ") and bad.stderr.endswith(b"\n")
            body = bad.stderr[len(prefix + b"Lua: "):-1]
            assert body and not any(c in body for c in (b"\r", b"\n", b"\033"))
        for flag in ("--log-colorize=", "-lsometimes"):
            bad = sp.run([exe, "-C", flag], cwd=root, env=env, capture_output=True, timeout=3)
            assert bad.returncode == 2
        for hosted in (False, True):
            for no_color, flag, tinted in ((None, [], True), ("1", ["-l"], False),
                                           ("", ["--log-colorize"], True), ("1", ["-lalways"], True),
                                           (None, ["-lnever"], False)):
                child_env = env.copy()
                child_env.pop("NO_COLOR", None)
                if no_color is not None:
                    child_env["NO_COLOR"] = no_color
                master, slave = os.openpty()
                try:
                    args = [exe, "-d", "info", *flag, "--client", str(server.pid)] if hosted else [exe]
                    args += ["--", "/bin/true"] if hosted else ["-dinfo", *flag, "-C"]
                    sp.run(args, cwd=root, env=child_env, stdout=sp.PIPE, stderr=slave, timeout=4, check=True)
                    assert select.select([master], [], [], 2)[0]
                    result = os.read(master, 1024)
                    label = b"\033[36mtermen:\033[0m" if tinted else b"termen:"
                    text = b" terminal started" if hosted else b" configuration valid"
                    assert result == label + text + b"\r\n", result
                finally:
                    os.close(master)
                    os.close(slave)
        silent = sp.run([exe, "--log-level=none", "-C", "-o", "locked-title=invalid"],
                        cwd=root, env=env, capture_output=True, timeout=3)
        assert silent.returncode == 230 and not silent.stderr
        external = sp.run([exe, "--client", str(server.pid), "-D", work.name,
                           "-d", "info", "-o", "environment.HOSTED_TEST=base", "--env", "HOSTED_TEST=value",
                           "--override", "locked-title=yes", "--", "/bin/sh", "-c",
                           'test -f marker && test "$HOSTED_TEST" = value && '
                           'test "$1" = "中文 space" && exit 19', "test", "中文 space"],
                          env=env, cwd=root, timeout=5, capture_output=True)
        assert external.stderr.strip() == b"termen: terminal started", external.stderr
        assert external.returncode == 19, external.returncode
        prefix = [exe, "--client", str(server.pid)]
        (work / "cwd.cmd").write_text("exit 42\n")
        source = Path(__file__).with_name("hosted_directory.lua").read_text(encoding="utf-8")
        scripts = root / "scripts"
        scripts.mkdir()
        (scripts / "phase").write_text("initial")
        (scripts / "init.lua").write_text('assert(not loaded) loaded=true return true')
        directories = []
        for code, args in ((43, prefix), (44, prefix + ["-E"]), (45, [exe])):
            project = root / f"project {code}"
            project.mkdir()
            (project / "cwd.cmd").write_text(f"exit {code}\n")
            (project / "init.lua").write_text('error("unexpected project script")')
            header = f'require("termen").module.load("././init.lua") local command,expected={{"/bin/sh","cwd.cmd"}},{code};\n'
            (scripts / f"{code}.lua").write_text(header + source, encoding="utf-8")
            probe = sp.Popen(args + ["-c", f"../scripts/{code}.lua", "--", "/bin/sh"],
                             cwd=project, env=env, stderr=sp.PIPE)
            clients.append(probe)
            directories.append((code, probe))
        for code, probe in directories:
            _, errors = probe.communicate(timeout=6)
            assert probe.returncode == code, (code, probe.returncode, errors)
        assert (scripts / "phase").read_text() == "committed"
        client_env = dict(env, TERMOLE_CLIENT_MARK="第一=one", TERMOLE_OVERRIDE="client",
                          TERMOLE_EMPTY="not-empty")
        client_env.pop("TERMOLE_SERVER_ONLY", None)
        sp.run(prefix + ["--no-wait", "-E", "-D", work.name, "--", "/bin/sh", "-c",
                         'while ! test -f gate; do sleep .03; done; echo "$TERMOLE_CLIENT_MARK" > finished; exit 42'],
               cwd=root, env=client_env, timeout=4, check=True)
        (root / "settings.lua").write_text(
            "local c={environment={TERMOLE_OVERRIDE='config',TERMOLE_FROM_SCRIPT='base',TERMOLE_FROM_CLI='base',"
            "TERMOLE_EMPTY='',TERMOLE_VALUE='中文=a=b'}} "
            "c.environment.TERMOLE_FROM_SCRIPT='script' c.environment.TERMOLE_FROM_CLI='script' return c")
        client_env["TERMOLE_CLIENT_MARK"] = "second"
        for flags, expected in [(["--client-environment"], "second|absent"), ([], "server|yes")]:
            probe = sp.run(prefix + flags + ["-c", "settings.lua",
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
        for bad in (["-N", "--", "missing-termen-18b77"],
                    ["-e"], ["--pipe", "--pipe", "/bin/true"],
                    ["--pipe", "--stderr", "--stderr", "/bin/true"],
                    ["--pipe", "-N", "--", "/bin/true"]):
            rejected = sp.run(prefix + bad, cwd=root, env=env, timeout=3, capture_output=True)
            assert rejected.returncode != 0
            if bad[0] != "-N":
                assert rejected.returncode == 2 and not rejected.stdout
                assert rejected.stderr.startswith(b"termen: ")
                assert b"Try 'termen --client --help'" in rejected.stderr
        # Neither the local parser nor the hosted parser owns these arguments.
        (root / "help-args.lua").write_text('local t=require("termen") local a=t.app.args() t.app.exit(#a==1 and a[1]=="--help" and 36 or 1)')
        for base in ([exe], prefix):
            for tail in (["--", "/bin/sh", "-c", 'test "$1" = --help && exit 36', "sh", "--help"],
                         ["-e", "/bin/sh", "-c", 'test "$1" = --help && exit 36', "sh", "--help"],
                         ["--lua", "help-args.lua", "--", "--help"]):
                passed = sp.run(base + ["--pipe"] + tail, cwd=root, env=env, timeout=5, capture_output=True)
                assert passed.returncode == 36 and not passed.stdout, passed
        two = sp.run(prefix + ["--", "/bin/sh", "-c", "exit 2"], cwd=root, env=env,
                     timeout=5, capture_output=True)
        assert two.returncode == 2 and not two.stderr
        wire = sp.Popen(prefix + ["--pipe", "--stderr", "-E", "--", sys.executable, "-c",
                        "import os,sys; os.write(1,b'\\xff'); "
                        "sys.stdout.buffer.write(sys.stdin.buffer.read()); "
                        "os.write(2,b'\\xfe'); sys.exit(37)"], cwd=root, env=client_env,
                        stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.PIPE)
        clients.append(wire)
        assert select.select([wire.stdout], [], [], 4)[0] and wire.stdout.read(1) == b"\xff"
        payload = bytes(range(256))*512+b"\0"
        out, err = wire.communicate(payload, timeout=5)
        assert (wire.returncode, len(out), err) == (37, len(payload), b"\xfe") and out == payload
        blocked = sp.Popen(prefix + ["--pipe", sys.executable, "-c",
                          "import os,time; assert os.isatty(2); print(os.getpid(),flush=True); time.sleep(60)"],
                           cwd=root, env=env, stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.PIPE)
        clients.append(blocked)
        assert select.select([blocked.stdout], [], [], 4)[0]
        child = int(blocked.stdout.readline())
        blocked.kill()
        blocked.wait()
        for _ in range(150):
            if not Path(f"/proc/{child}").exists():
                break
            time.sleep(.02)
        else:
            raise AssertionError("external pipe child survived client")
        assert blocked.stderr.read() == b""
        # A sibling watching the server must not become the application's
        # child, retain its output descriptors or leave zombies in the server.
        check_children = """
import os, sys, time
child = os.fork()
if not child:
    os._exit(29)
assert os.wait() == (child, 29 << 8)
try:
    os.waitpid(-1, os.WNOHANG)
except ChildProcessError:
    pass
else:
    sys.exit(51)
os.close(1)
if sys.stdin.readline() != 'done\\n':
    sys.exit(52)
os.close(0)
for _ in range(300):
    if os.path.exists('finish-streams'):
        sys.exit(41)
    time.sleep(.01)
sys.exit(53)
"""
        with sp.Popen(prefix + ["--pipe", sys.executable, "-c", check_children],
                      cwd=root, env=env, stdin=sp.PIPE, stdout=sp.PIPE) as session:
            assert select.select([session.stdout], [], [], 4)[0]
            assert session.stdout.read(1) == b"" and session.poll() is None
            session.stdin.write(b"done\n")
            session.stdin.flush()
            poller = select.poll()
            poller.register(session.stdin, select.POLLERR)
            assert poller.poll(2000) == [(session.stdin.fileno(), select.POLLERR)]
            assert session.poll() is None
            (root / "finish-streams").touch()
            assert session.wait(timeout=4) == 41
        for task in Path(f"/proc/{server.pid}/task").iterdir():
            try:
                children = (task / "children").read_text().split()
            except (FileNotFoundError, ProcessLookupError):
                continue
            for pid in children:
                assert alive(pid) or not Path(f"/proc/{pid}").exists(), f"unreaped hosted child {pid}"
        # A descendant holding the PTY and caller streams must not delay
        # delivery of the root exit code, even if it ignores the hangup.
        for finish in (True, False):
            program = """
import os, signal, sys, time
signal.signal(signal.SIGHUP, signal.SIG_IGN)
child = os.fork()
if child == 0:
    time.sleep(15)
    os._exit(1)
print(os.getpid(), child, flush=True)
sys.exit(19 if sys.stdin.readline().strip() == 'finish' else 21)
"""
            tree = sp.Popen(prefix + ["--pipe", sys.executable, "-c", program],
                            cwd=root, env=env, stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.PIPE)
            clients.append(tree)
            assert select.select([tree.stdout], [], [], 4)[0]
            parent, leaf = map(int, tree.stdout.readline().split())
            assert alive(parent) and alive(leaf)
            if finish:
                tree.stdin.write(b"finish\n")
                tree.stdin.flush()
                assert tree.wait(timeout=4) == 19
            else:
                tree.kill()
                tree.wait(timeout=4)
            for _ in range(150):
                if not alive(parent) and not alive(leaf):
                    break
                time.sleep(.02)
            else:
                raise AssertionError(f"tree survived finish={finish}")
            assert tree.stdout.read() == b""
            assert all(p.poll() is None for p in clients[:2])
        # Do not read or write after startup. EOF and EPIPE cannot wake this
        # task, so cleanup must be triggered by the launching process exiting.
        idle = """
import os, signal, time
signal.signal(signal.SIGHUP, signal.SIG_IGN)
child = os.fork()
if child:
    print(os.getpid(), child, flush=True)
time.sleep(8)
"""
        caller_script = """
import subprocess as sp, sys
client = sp.Popen(sys.argv[1:], stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.PIPE)
print(client.pid, client.stdout.readline().decode().strip(), flush=True)
sys.exit(12 if input() == 'exit 12' else 13)
"""
        survivors = []
        for target in ([exe], prefix):
            after_eof = sp.run(target + ["--pipe", "--", sys.executable, "-c",
                               "import sys,time; assert not sys.stdin.read(); time.sleep(.15); "
                               "print('after EOF'); sys.exit(42)"],
                               input=b"", capture_output=True, cwd=root, env=env, timeout=5)
            assert after_eof.returncode == 42 and after_eof.stdout == b"after EOF\n", after_eof
            with sp.Popen([sys.executable, "-c", caller_script] + target +
                          ["--pipe", "--", sys.executable, "-c", idle],
                          cwd=root, env=env, stdin=sp.PIPE, stdout=sp.PIPE) as caller:
                assert select.select([caller.stdout], [], [], 4)[0]
                owned = list(map(int, caller.stdout.readline().split()))
                assert len(owned) == 3 and all(map(alive, owned))
                caller.stdin.write(b"exit 12\n")
                caller.stdin.flush()
                assert caller.wait(timeout=5) == 12
            deadline = time.monotonic() + 5
            while any(map(alive, owned)) and time.monotonic() < deadline:
                time.sleep(.02)
            remaining = [pid for pid in owned if alive(pid)]
            print("caller exit=12", target, "client/root/leaf", owned, "remaining", remaining, flush=True)
            if remaining:
                survivors.append((target, remaining))
            assert all(p.poll() is None for p in clients[:2])
        assert not survivors, survivors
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
        if len(sys.argv) > 3:
            stream = Path(sys.argv[3]).resolve()
            (root / "process_reload_test").symlink_to(stream)
            reply = sp.run([exe, "--client", str(server.pid), "-c", str(Path(sys.argv[4]).resolve()), "-e", stream, "session"],
                           cwd=root, env=env, capture_output=True, timeout=20)
            assert reply.returncode == 43, (reply.returncode, reply.stderr)
        def shutdown(owner, sig):
            # Shut down the listener with two active jobs. Keep their input open
            # so EOF cannot account for either task exiting.
            pending = []
            descendants = []
            for _ in range(2):
                client = sp.Popen([exe, "--client", str(owner.pid), "--pipe", "--",
                                   sys.executable, "-c", idle], cwd=root, env=env,
                                  stdin=sp.PIPE, stdout=sp.PIPE, stderr=sp.PIPE)
                clients.append(client)
                pending.append(client)
                assert select.select([client.stdout], [], [], 4)[0]
                descendants.extend(map(int, client.stdout.readline().split()))
            assert len(set(descendants)) == 4 and all(map(alive, descendants))
            assert all(c.poll() is None for c in pending)
            deadline = time.monotonic() + 5
            owner.send_signal(sig)
            assert owner.wait(timeout=5) == (0 if sig == signal.SIGTERM else -sig)
            for client in pending:
                assert client.wait(timeout=max(0, deadline-time.monotonic())) != 0, "canceled command reported success"
            while any(map(alive, descendants)) and time.monotonic() < deadline:
                time.sleep(.02)
            assert not any(map(alive, descendants)), descendants
            print("server shutdown", sig, "stopped both active trees", descendants, flush=True)

        shutdown(server, signal.SIGTERM)
        with sp.Popen([exe, "--server", "--print-pid=1"], cwd=root, env=env, stdout=sp.PIPE) as abrupt:
            try:
                assert abrupt.stdout.read() == f"{abrupt.pid}\n".encode()
                shutdown(abrupt, signal.SIGKILL)
            finally:
                if abrupt.poll() is None:
                    abrupt.kill()
    finally:
        for client in clients:
            if client.poll() is None:
                client.kill()
            client.wait()
        server.terminate()
        server.wait(timeout=4)
        x.XCloseDisplay(display)
