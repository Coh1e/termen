"""Real XIM composition. Run only inside xvfb-run and dbus-run-session."""
import os
from pathlib import Path
import select
import subprocess
import sys
import tempfile
import time
import tty


def child():
    tty.setraw(0)
    os.write(1, b"\033[6;12H")
    data = bytearray()
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline:
        if not select.select([0], [], [], 0.4)[0]:
            if b"\r" in data:
                break
            continue
        chunk = os.read(0, 256)
        if not chunk:
            break
        data.extend(chunk)
        if data == "你好".encode():
            os.write(1, b"\033[12;32H")
            Path("moved").touch()
    Path("received").write_bytes(data)


def until(check):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        value = check()
        if value:
            return value
        time.sleep(0.05)
    raise RuntimeError(f"timeout waiting for {check}")


def test(directory):
    exe, server, remote, tool = sys.argv[2:]
    script = Path(__file__).resolve()
    os.chdir(directory)
    os.environ.update(HOME=directory, LC_ALL="C.UTF-8", XMODIFIERS="@im=fcitx",
                      XDG_CONFIG_HOME=directory, XDG_RUNTIME_DIR=directory,
                      XDG_DATA_HOME=directory, XDG_CACHE_HOME=directory)
    os.environ.pop("WAYLAND_DISPLAY", None)
    Path("fcitx5").mkdir()
    Path("fcitx5/profile").write_text(
        "[Groups/0]\nName=Default\nDefault Layout=us\nDefaultIM=pinyin\n"
        "[Groups/0/Items/0]\nName=keyboard-us\nLayout=\n"
        "[Groups/0/Items/1]\nName=pinyin\nLayout=\n[GroupOrder]\n0=Default\n")

    def query(*args):
        return subprocess.run(args, capture_output=True, text=True, timeout=3).stdout.strip()

    def send(*args):
        subprocess.run([tool, *args], timeout=3, check=True)

    def geometry(window):
        fields = query(tool, "getwindowgeometry", "--shell", window).splitlines()
        return dict(field.split("=", 1) for field in fields)

    def candidate():
        window = query(tool, "search", "--onlyvisible", "--name", "^Fcitx5 Input Window$")
        if window:
            box = geometry(window.splitlines()[0])
            if int(box.get("WIDTH", 0)) > 80:
                return int(box["X"]), int(box["Y"])

    engine = subprocess.Popen([server, "--disable=wayland,waylandim,clipboard,notifications,"
                               "notificationitem,ibusfrontend"])
    term = None
    try:
        # The daemon may have no input context until the window is focused.
        until(lambda: subprocess.run([remote], capture_output=True, timeout=3).returncode == 0)
        term = subprocess.Popen([exe, "-c", script.with_name("window.toml"), "-e",
                                 sys.executable, script, "--child"])
        window = until(lambda: query(tool, "search", "--onlyvisible", "--name",
                                     "^Termole configuration test$"))
        box = geometry(window)
        send("windowfocus", window)
        time.sleep(0.4)
        subprocess.run([remote, "-s", "pinyin"], check=True)
        until(lambda: query(remote, "-n") == "pinyin")
        until(lambda: not candidate())
        send("type", "--delay", "90", "nihao")
        first = until(candidate)
        send("key", "space")
        until(Path("moved").exists)
        until(lambda: not candidate())
        send("type", "--delay", "90", "nihao")
        second = until(candidate)
        send("key", "Escape")
        until(lambda: not candidate())
        send("key", "Return")
        status = term.wait(timeout=5)
        data = Path("received").read_bytes()
        print(first, second, data.hex(), status)
        if status or data != "你好\r".encode():
            raise RuntimeError("commit, cancellation or Enter mismatch")
        for pos, row, column in ((first, 6, 12), (second, 12, 32)):
            dx = pos[0] - int(box["X"]) - (column - 1) * int(box["WIDTH"]) // 93
            dy = pos[1] - int(box["Y"]) - row * int(box["HEIGHT"]) // 27
            if abs(dx) > 16 or abs(dy) > 32:
                raise RuntimeError(f"candidate displaced by {dx},{dy}")
    finally:
        if term and term.poll() is None:
            term.wait(timeout=22)
            if Path("received").exists():
                print("PTY bytes at timeout:", Path("received").read_bytes().hex())
        subprocess.run([remote, "-e"], timeout=3)
        engine.wait(timeout=5)


if __name__ == "__main__":
    if sys.argv[1:] == ["--child"]:
        child()
    elif len(sys.argv) == 6 and sys.argv[1] == "--isolated":
        with tempfile.TemporaryDirectory() as tmp:
            test(tmp)
    else:
        sys.exit("Use ctest -R '^x11_pinyin$' with Xvfb and an isolated D-Bus session")
