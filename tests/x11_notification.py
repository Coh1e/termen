"""Run under dbus-run-session and Xvfb. No connection to the user's desktop."""
import os
import pathlib
import subprocess
import sys
import tempfile
import time
import tty


def child():
    tty.setraw(0)

    def send(data):
        os.write(1, data.encode())

    def expect(data):
        for byte in data.encode():
            if os.read(0, 1) != bytes([byte]):
                sys.exit(42)

    send("\033c\033]99;p=?;\a")
    expect("\033]99;i=0:p=?;p=title,body,?,close,alive,icon,buttons:a=focus,report:c=1:"
           "o=unfocused,invisible,always:u=0,1,2:w=1:s=system,silent,error,warn,warning,info,question\a")
    send("\033]99;i=job:d=0:a=-focus,report:c=1:f=5bel5YW3:t=am9i:u=2:w=7000;标题\a"
         "\033]99;i=job:p=body:d=0;正文 <&>\a"
         "\033]99;i=job:p=buttons;A&B\u2028打开🦀\a")
    expect("ready")
    # Wait for asynchronous acceptance before querying the live ID.
    for _ in range(100):
        send("\033]99;i=q:p=alive;\a")
        expect("\033]99;i=q:p=alive;")
        if os.read(0, 1) == b"j":
            expect("ob\033\\")
            break
        expect("\\")
        time.sleep(0.01)
    else:
        sys.exit(43)
    pathlib.Path("accepted").touch()
    expect("\033]99;i=job;2\033\\\033]99;i=job:p=close;\033\\clicked")
    send("\033]99;p=alive;\a")
    expect("\033]99;i=0:p=alive;\033\\")
    time.sleep(1.1)
    send("\033]99;i=expiry:c=1;timeout\a")
    expect("\033]99;i=expiry:p=close;\033\\")
    send("\033]99;p=alive;\a")
    expect("\033]99;i=0:p=alive;\033\\")
    time.sleep(1.1)
    send("\033]99;i=late:s=aW5mbw==;cancel\a")
    while not pathlib.Path("pending").exists():
        time.sleep(0.01)
    send("\033]99;i=late:p=close;\a\033[5n")
    expect("\033[0n")
    pathlib.Path("cancelled").touch()
    while not pathlib.Path("withdrawn").exists():
        time.sleep(0.01)
    send("\033]99;p=alive;\a")
    expect("\033]99;i=0:p=alive;\033\\")
    pathlib.Path("passed").touch()


if sys.argv[1] == "child":
    child()
    sys.exit(0)

import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

SERVICE = "org.freedesktop.Notifications"
DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
name = dbus.service.BusName(SERVICE, bus=bus, do_not_queue=True)


class Server(dbus.service.Object):
    shown = 0
    closed = []

    @dbus.service.signal(SERVICE, signature="us")
    def ActionInvoked(self, ident, key):
        pass

    @dbus.service.signal(SERVICE, signature="uu")
    def NotificationClosed(self, ident, reason):
        pass

    def click(self):
        if not pathlib.Path("accepted").exists():
            return True
        self.ActionInvoked(16, "1")
        self.ActionInvoked(17, "3")
        self.ActionInvoked(17, "2")
        self.ActionInvoked(17, "2")
        return False

    @dbus.service.method(SERVICE, in_signature="susssasa{sv}i", out_signature="u")
    def Notify(self, app, replaces, icon, title, body, actions, hints, timeout):
        self.shown += 1
        if self.shown == 1:
            assert app == "工具" and replaces == 0 and icon == "utilities-terminal"
            assert title == "标题" and body == "正文 &lt;&amp;&gt;"
            assert list(actions) == ["default", "Open", "1", "A&B", "2", "打开🦀"]
            assert hints["urgency"] == 2 and hints["category"] == "job"
            assert hints["suppress-sound"] and timeout == 7000
            GLib.timeout_add(30, self.click)
            return 17
        if self.shown == 3:
            assert title == "cancel" and hints["sound-name"] == "dialog-information"
            pathlib.Path("pending").touch()
            deadline = time.monotonic() + 2
            while not pathlib.Path("cancelled").exists():
                assert time.monotonic() < deadline
                time.sleep(0.01)
            return 19
        assert self.shown == 2 and title == "timeout"
        GLib.timeout_add(100, lambda: self.NotificationClosed(18, 1))
        return 18

    @dbus.service.method(SERVICE, in_signature="u", out_signature="")
    def CloseNotification(self, ident):
        self.closed.append(int(ident))
        if ident == 19:
            pathlib.Path("withdrawn").touch()


server = Server(name, "/org/freedesktop/Notifications")
loop = GLib.MainLoop()
with tempfile.TemporaryDirectory() as folder:
    os.chdir(folder)
    pathlib.Path("window.toml").write_text("[desktop-notifications]\ninhibit-when-focused=false\n")
    pathlib.Path("window.js").write_text("""
termole.on("notification", e => {if (e.title==="标题") termole.send("ready");});
termole.on("notificationClick", e => {
    if (e.button===2 && e.buttons[1]==="打开🦀" && e.cols>0 && e.rows>0 && e.title==="标题")
        termole.send("clicked");
});
""")
    process = subprocess.Popen([sys.argv[1], "-c", "window.toml", "--script", "window.js",
                                "-e", sys.executable, __file__, "child"])

    def poll():
        if process.poll() is not None:
            loop.quit()
            return False
        return True

    GLib.timeout_add(50, poll)
    GLib.timeout_add_seconds(9, loop.quit)
    try:
        loop.run()
        print("shown", server.shown, "closed", server.closed, "exit", process.poll(), flush=True)
        assert process.poll() == 0 and pathlib.Path("passed").exists()
        assert server.shown == 3 and server.closed == [17, 19]
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(timeout=2)
