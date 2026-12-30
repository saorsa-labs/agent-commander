"""The keys, the notices and the microphone on Linux, each against a desktop of its own that only this test sees.

    linux_test.py PROGRAM x11|portal|notices|sound|pulse

PROGRAM is made of look_linux.c by run-linux.sh. Nothing here touches the desktop or the sound of whoever runs it.
"""

import math
import os
import re
import signal
import subprocess
import sys
import tempfile
import threading
import time
from array import array
from pathlib import Path

HERE = Path(__file__).parent
ONE, WRONG, TWO, SECRET, SEND = 1, 2, 4, 16, 32
UNKNOWN, READY, REFUSED = 0, 1, 2
started = []


def start(args, env, **more):
    child = subprocess.Popen(args, env=env, text=True, start_new_session=True, **more)
    started.append(child)
    return child


def end_all():
    for child in reversed(started):
        if child.poll() is None:
            try:
                os.killpg(child.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            child.wait()


def until(what, seconds=5.0):
    """Waits until `what` is true, and gives it back."""
    end = time.monotonic() + seconds
    while True:
        if is_ := what():
            return is_
        if time.monotonic() > end:
            raise AssertionError(f"not within {seconds} s, line {sys._getframe(1).f_lineno}")
        time.sleep(0.01)


class Look:
    """The program, and all that it said."""

    def __init__(self, env):
        self.lines = []
        self.child = start([PROGRAM], env, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        for line in self.child.stdout:
            self.lines.append(line.rstrip("\n"))

    def do(self, line):
        self.child.stdin.write(line + "\n")
        self.child.stdin.flush()

    def ask(self, line, word, seconds=8.0):
        before = len(self.lines)
        self.do(line)
        return until(lambda: next((l for l in self.lines[before:] if l.startswith(word + " ") or l == word), None), seconds)

    def last(self, word):
        return next((l[len(word) + 1 :] for l in reversed(self.lines) if l.startswith(word + " ")), None)

    @property
    def held(self):
        return int(self.last("keys").split()[0])

    @property
    def others(self):
        return int(self.last("keys").split()[1])

    @property
    def names(self):
        stands, hold, send = self.last("names").split("|")
        return int(stands), hold, send

    def quit(self):
        self.do("quit")
        assert self.child.wait(20) == 0, f"it ended with {self.child.returncode}"


def clean_env(**more):
    """Only what a session has, and a home of its own."""
    home = tempfile.mkdtemp(dir=TEMP)
    run = tempfile.mkdtemp(dir=TEMP)
    env = {"PATH": "/usr/bin:/bin", "HOME": home, "XDG_RUNTIME_DIR": run, "LANG": "C.UTF-8"}
    for keep in ("ASAN_OPTIONS", "TSAN_OPTIONS", "UBSAN_OPTIONS"):
        if keep in os.environ:
            env[keep] = os.environ[keep]
    return env | more


BUS = """<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:tmpdir=/tmp</listen>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>"""


def with_bus(env):
    # One that starts nobody.
    config = Path(tempfile.mkdtemp(dir=TEMP), "bus.conf")
    config.write_text(BUS)
    bus = start(["dbus-daemon", f"--config-file={config}", "--nofork", "--print-address"], env, stdout=subprocess.PIPE)
    address = bus.stdout.readline().strip()
    return env | {"DBUS_SESSION_BUS_ADDRESS": address, "DBUS_SYSTEM_BUS_ADDRESS": address}


def run(env, *args, **more):
    return subprocess.run(args, env=env, check=True, text=True, capture_output=True, **more).stdout


# X11.


def x11():
    env = clean_env()
    server = start(["Xvfb", "-displayfd", "1", "-screen", "0", "800x600x24", "-nolisten", "tcp"], env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    env["DISPLAY"] = ":" + server.stdout.readline().strip()

    def do(*args):
        run(env, "xdotool", *args)

    run(env, "setxkbmap", "us")
    look = Look(env)
    look.do("look")
    until(lambda: look.last("names"))
    assert look.names == (READY, "Ctrl and left Alt", ""), look.names
    time.sleep(0.5)
    assert (look.held, look.others) == (0, 0)

    counts = 1 if not PROGRAM.endswith("look") else 0
    pressed = 0
    # Both Ctrl, the left Alt and the right one, both Shift, Super. By number, because xdotool presses more for some names.
    for key, bits in {"37": ONE, "105": ONE, "64": TWO, "108": WRONG, "50": WRONG, "62": WRONG, "133": WRONG}.items():
        do("keydown", key)
        until(lambda: look.held == bits)
        do("keyup", key)
        until(lambda: look.held == 0)
    assert look.others == pressed, "a modifier was counted"
    do("keydown", "Control_L", "keydown", "Alt_L")
    until(lambda: look.held == ONE | TWO)
    do("key", "x")
    pressed += counts
    until(lambda: look.others == pressed)
    do("keyup", "Control_L")
    until(lambda: look.held == TWO)
    do("keyup", "Alt_L")
    until(lambda: look.held == 0)

    # One that is held for long goes down once.
    do("keydown", "a")
    time.sleep(1.5)
    do("keyup", "a")
    pressed += counts
    time.sleep(0.3)
    assert look.others == pressed, f"{look.others} and not {pressed}"

    for button in (1, 2, 3, 8, 9):
        do("mousedown", str(button))
        pressed += counts
        until(lambda: look.others == pressed and look.held == (SECRET if button < 4 else 0))
        do("mouseup", str(button))
        until(lambda: look.held == 0)
    for wheel in (4, 5, 6, 7):
        do("click", str(wheel))
    time.sleep(0.3)
    assert look.others == pressed, "the wheel was counted"

    # Another layout: AltGr, and a keyboard where Caps Lock is Ctrl.
    run(env, "setxkbmap", "de", "-option", "ctrl:nocaps")
    time.sleep(0.4)
    do("keydown", "108")
    until(lambda: look.held == WRONG)
    do("keyup", "108")
    until(lambda: look.held == 0)
    do("keydown", "66")
    until(lambda: look.held == ONE)
    do("keyup", "66")
    until(lambda: look.held == 0)
    run(env, "setxkbmap", "us", "-option", "")

    # While another program holds the keyboard, as an open menu does.
    grab = start([sys.executable, "-c", GRAB], env, stdout=subprocess.PIPE)
    assert grab.stdout.readline() == "held\n"
    do("keydown", "Control_L", "keydown", "Alt_L")
    until(lambda: look.held == ONE | TWO)
    do("key", "y")
    pressed += counts
    until(lambda: look.others == pressed)
    do("keyup", "Control_L", "keyup", "Alt_L")
    until(lambda: look.held == 0)
    os.killpg(grab.pid, signal.SIGKILL)

    # When nobody looks, nothing listens, and nothing of that time is told later.
    threads = lambda: len(os.listdir(f"/proc/{look.child.pid}/task"))
    many = threads()
    look.do("look away")
    until(lambda: threads() == many - 1)
    do("key", "a", "key", "b")
    look.do("look")
    until(lambda: threads() == many)
    time.sleep(0.5)
    assert look.others == pressed

    # The server goes away, and the program does not.
    os.killpg(server.pid, signal.SIGKILL)
    until(lambda: look.names[0] == REFUSED)
    print("  without a server:", look.names[1])
    look.quit()


# XGrabKeyboard, through the library that every X11 system has.
GRAB = """
import ctypes, time
x = ctypes.CDLL("libX11.so.6")
x.XOpenDisplay.restype = ctypes.c_void_p
x.XDefaultRootWindow.restype = ctypes.c_ulong
d = ctypes.c_void_p(x.XOpenDisplay(None))
assert x.XGrabKeyboard(d, ctypes.c_ulong(x.XDefaultRootWindow(d)), 0, 1, 1, ctypes.c_ulong(0)) == 0
x.XSync(d, 0)
print("held", flush=True)
time.sleep(60)
"""


# Wayland.


class Desktop:
    def __init__(self, env, how):
        self.env = env
        self.child = start([sys.executable, str(HERE / "pretend_linux.py"), how], env, stdout=subprocess.PIPE)
        assert self.child.stdout.readline() == "ready\n"

    def hand(self, method, *args, to="org.freedesktop.portal.Desktop", at="/org/freedesktop/portal/desktop"):
        return run(self.env, "gdbus", "call", "--session", "-d", to, "-o", at, "-m", f"test.Hand.{method}", *map(str, args))

    def calls(self):
        return re.findall(r"'((?:[^'\\]|\\.)*)'", self.hand("Calls"))

    def quit(self):
        self.hand("Quit")
        self.child.wait(5)


def wayland(how, **more):
    env = with_bus(clean_env(WAYLAND_DISPLAY="not-there", XDG_SESSION_TYPE="wayland", DISPLAY=":987", **more))
    desktop = Desktop(env, how)
    look = Look(env)
    return env, desktop, look


def portal():
    env, desktop, look = wayland("grant")
    assert look.ask("possible", "possible") == "possible 1"
    time.sleep(0.5)
    assert desktop.calls() == [], "asking whether it is possible started something"
    look.do("look")
    until(lambda: look.last("names") and look.names[0] == READY)
    assert look.names == (READY, "Ctrl+Alt+Space", "Ctrl+Alt+Return")
    assert desktop.calls() == ["Register com.saorsalabs.mootstone", "CreateSession", "BindShortcuts talk=CTRL+ALT+space send=CTRL+ALT+Return"], desktop.calls()
    entry = Path(env["HOME"], ".local/share/applications/com.saorsalabs.mootstone.desktop")
    assert f'Exec="{PROGRAM}"' in entry.read_text() and "NoDisplay=true" in entry.read_text()

    desktop.hand("Press", "talk", "true")
    until(lambda: look.held == ONE | TWO)
    desktop.hand("Press", "talk", "false")
    until(lambda: look.held == 0)
    # Down and up before anybody could look.
    for name, bits in (("send", SEND), ("talk", ONE | TWO)):
        before = len(look.lines)
        desktop.hand("Tap", name)
        until(lambda: look.lines[before:] == [f"keys {bits} 0", "keys 0 0"])
    # A release that was lost: the next press ends the first.
    desktop.hand("Press", "talk", "true")
    until(lambda: look.held == ONE | TWO)
    time.sleep(2.4)
    before = len(look.lines)
    desktop.hand("Press", "talk", "true")
    until(lambda: look.lines[before:] == ["keys 0 0", f"keys {ONE | TWO} 0"])
    desktop.hand("Press", "talk", "false")
    until(lambda: look.held == 0)
    desktop.hand("Press", "send", "true")
    until(lambda: look.held == SEND)
    until(lambda: look.held == 0, 3)
    # Held for longer than anybody speaks, it ends by itself.
    desktop.hand("Press", "talk", "true")
    until(lambda: look.held == ONE | TWO)
    time.sleep(2.7)
    assert look.held == ONE | TWO
    until(lambda: look.held == 0, 1)
    desktop.hand("Press", "talk", "false")
    # What was pressed while nobody looked is forgotten.
    look.do("look away")
    time.sleep(2.3)
    desktop.hand("Tap", "send")
    desktop.hand("Press", "talk", "true")
    before = len(look.lines)
    look.do("look")
    time.sleep(0.3)
    assert look.lines[before:] == []
    desktop.hand("Press", "talk", "false")
    # The person chooses other keys in the settings, or none.
    for said, is_ in {"Meta+F": "Meta+F", "Press F9": "F9", "Press <Control><Alt>space": "Ctrl+Alt+Space", "Dr\u00fccken Sie <Super><Shift>f oder <Alt>b": "Super+Shift+F"}.items():
        desktop.hand("Choose", said)
        until(lambda: look.names == (READY, is_, ""))
    desktop.hand("Choose", "")
    until(lambda: look.names[0] == REFUSED and "Choose some" in look.names[1])
    desktop.hand("Choose", "Meta+F")
    until(lambda: look.names[0] == READY)

    # The screen is locked, or the computer sleeps, while it is held.
    for method, to, at in (
        ("Lock", "org.freedesktop.login1", "/org/freedesktop/login1/session/auto"),
        ("Sleep", "org.freedesktop.login1", "/org/freedesktop/login1"),
        ("Cover", "org.gnome.ScreenSaver", "/org/gnome/ScreenSaver"),
    ):
        desktop.hand("Press", "talk", "true")
        until(lambda: look.held == ONE | TWO)
        desktop.hand(method, "true", to=to, at=at)
        until(lambda: look.held == 0, 1)
        desktop.hand(method, "false", to=to, at=at)
        time.sleep(0.2)
        assert look.held == 0
        desktop.hand("Press", "talk", "false")

    # The portal starts again while it is held.
    desktop.hand("Press", "talk", "true")
    until(lambda: look.held == ONE | TWO)
    desktop.quit()
    until(lambda: look.held == 0)
    desktop = Desktop(env, "grant")
    until(lambda: len(desktop.calls()) == 3)
    time.sleep(0.2)
    desktop.hand("Press", "talk", "true")
    until(lambda: look.held == ONE | TWO)
    desktop.hand("Press", "talk", "false")
    # The desktop ends the session, twice in a row: the second time it waits longer.
    desktop.hand("EndSession")
    until(lambda: len(desktop.calls()) == 6, 6)
    # Nobody looks for long: then it ends the session.
    until(lambda: look.names[0] == READY)
    look.do("look away")
    until(lambda: desktop.calls()[-1] == "Close", 34)
    look.quit()

    for how, said in (("refuse", "gave this app no keys"), ("fail", "gave this app no keys"), ("none", "no shortcuts"), ("stranger", "which app"), ("nokeys", "no keys for this yet")):
        env, desktop, look = wayland(how)
        look.do("look")
        until(lambda: look.last("names") and look.names[0] == REFUSED, 8)
        assert said in look.names[1], look.names
        time.sleep(0.8)
        # It does not ask the person again and again.
        assert sum("Bind" in c for c in desktop.calls()) <= 1
        if how == "refuse":
            look.do("look away")
            time.sleep(3)
            look.do("look")
            until(lambda: sum("Bind" in c for c in desktop.calls()) == 2)
        look.quit()
    for how in ("gnome48", "old"):
        env, desktop, look = wayland(how)
        look.do("look")
        until(lambda: look.last("names") and look.names[0] == READY)
        look.quit()
    # The question is on the screen and nobody answers yet.
    env, desktop, look = wayland("silent")
    look.do("look")
    until(lambda: any("Bind" in c for c in desktop.calls()))
    time.sleep(1)
    assert look.names[0] == UNKNOWN
    look.quit()
    # There is no portal, and there is no bus.
    env = with_bus(clean_env(WAYLAND_DISPLAY="not-there"))
    for one, said in ((env, "no shortcuts"), (clean_env(WAYLAND_DISPLAY="not-there"), "cannot be asked")):
        look = Look(one)
        look.do("look")
        until(lambda: look.last("names") and look.names[0] == REFUSED)
        assert said in look.names[1], look.names
        look.quit()


    kde()
    gnome()


def kde():
    """It keeps a shortcut without keys after a no. Only then is it taken away, and never the keys that somebody chose."""
    for how, gone in (("kde", []), ("kde-no", ["unregister com.saorsalabs.mootstone talk", "unregister com.saorsalabs.mootstone send"])):
        env, desktop, look = wayland(how, XDG_CURRENT_DESKTOP="KDE")
        look.do("look")
        until(lambda: look.last("names") and look.names[0] == READY)
        assert [c for c in desktop.calls() if "unregister" in c] == gone, desktop.calls()
        look.quit()


def gnome():
    """It says again and again that a key went down, and when Ctrl goes up first it never says that the key went up."""
    held = [f"keys {ONE | TWO} 0", "keys 0 0"]
    env, desktop, look = wayland("grant", XDG_CURRENT_DESKTOP="ubuntu:GNOME")
    look.do("look")
    until(lambda: look.last("names") and look.names[0] == READY)
    for ms, least, most in ((1500, 1.4, 2.6), (1500, 1.4, 2.4), (0, 0.5, 1.4), (5000, 2.8, 3.5), (1500, 1.4, 2.4)):
        before, start = len(look.lines), time.monotonic()
        desktop.hand("Repeat", "talk", ms)
        until(lambda: look.held == ONE | TWO)
        until(lambda: look.held == 0, 5)
        took = time.monotonic() - start
        assert least < took < most, (ms, took)
        # What is said again is no other press, not even after it was held for longer than anybody speaks.
        time.sleep(max(0, ms / 1000 - took) + 0.6)
        assert look.lines[before:] == held, look.lines[before:]
        # However long nobody speaks, the next time it ends as soon as before.
        if ms == 5000:
            time.sleep(3)
    look.quit()

    # Somebody has switched that off. The first time that is not known, and after that it is held for as long as they like.
    env, desktop, look = wayland("grant", XDG_CURRENT_DESKTOP="GNOME")
    look.do("look")
    until(lambda: look.last("names") and look.names[0] == READY)
    for still in (0, ONE | TWO):
        desktop.hand("Press", "talk", "true")
        until(lambda: look.held == ONE | TWO)
        time.sleep(2.6)
        assert look.held == still
        desktop.hand("Press", "talk", "false")
        until(lambda: look.held == 0)
    look.quit()


def notices():
    env, desktop, look = wayland("grant")
    notes = lambda: [c for c in desktop.calls() if "Notif" in c]
    assert look.ask("only", "only") == "only 1"
    more = "suppress-sound=1,transient=1,urgency=1"
    # GNOME shows nothing that is less urgent than this.
    look.do("say Listening|")
    until(lambda: len(notes()) == 1)
    assert notes()[0].startswith("Notify 0 Listening||" + more) and notes()[0].endswith("|default Open"), notes()
    for i in range(30):
        look.do(f"say Writing|<b>{i}</b> & \u202ea\tb")
        time.sleep(0.03)
    until(lambda: any("29" in n for n in notes()))
    assert len(notes()) <= 3 and "Writing|&lt;b&gt;29&lt;/b&gt; &amp; a b|" in notes()[-1] and notes()[-1].startswith("Notify 1 "), notes()
    look.do("say Hint|Listening~Let go to end")
    until(lambda: r"Hint|Listening\nLet go to end|" in notes()[-1])
    look.do("say Long|" + "\u00e4" * 30000)
    until(lambda: "Long" in notes()[-1])
    assert notes()[-1].split("|")[1].endswith("\u00e4\u2026"), notes()[-1][-80:]
    desktop.hand("Click", to="org.freedesktop.Notifications", at="/org/freedesktop/Notifications")
    until(lambda: "clicked" in look.lines)
    look.do("end")
    until(lambda: notes()[-1] == "CloseNotification 1")
    time.sleep(0.2)
    assert look.lines.count("clicked") == 1
    look.do("say Again|x")
    until(lambda: notes()[-1].startswith("Notify 0 Again"))
    look.do("end")
    look.quit()


# The microphone.


def tone(path, high):
    """A minute of a tone, as raw floats, 48000 in a second."""
    second = array("f", (0.25 * math.sin(2 * math.pi * high * i / 48000) for i in range(48000)))
    path.write_bytes(second.tobytes() * 60)
    return path


class Sound:
    """A sound system without any device but the ones that are made up here."""

    def __init__(self, kind):
        self.kind = kind
        self.env = with_bus(clean_env())
        self.desktop = Desktop(self.env, "none")
        quiet = {"stdout": subprocess.DEVNULL, "stderr": subprocess.DEVNULL}
        if kind == "pipewire":
            start(["pipewire"], self.env, **quiet)
            until(lambda: Path(self.env["XDG_RUNTIME_DIR"], "pipewire-0").exists())
            start(["wireplumber"], self.env, **quiet)
        self.quiet = quiet
        self.serve()

    def serve(self):
        args = ["pipewire-pulse"] if self.kind == "pipewire" else [os.environ["PULSEAUDIO"], "-n", "--daemonize=no", "--exit-idle-time=-1", "-L", "module-native-protocol-unix"]
        env = self.env | ({"LD_LIBRARY_PATH": os.environ["PULSEAUDIO_LIBS"], "PULSE_DLPATH": os.environ["PULSEAUDIO_MODULES"]} if self.kind != "pipewire" else {})
        self.server = start(args, env, **self.quiet)
        until(lambda: subprocess.run(["pactl", "info"], env=self.env, capture_output=True).returncode == 0, 10)

    def ctl(self, *args):
        # What was just made is not always there at once.
        for _ in range(20):
            done = subprocess.run(["pactl", *args], env=self.env, text=True, capture_output=True)
            if not done.returncode:
                return done.stdout
            time.sleep(0.1)
        raise AssertionError(f"pactl {args}: {done.stderr}")

    def microphone(self, name, high):
        """One that hears a tone. Behind it is a wire, whose end is a real source and not the monitor of something."""
        self.ctl("load-module", "module-null-sink", f"sink_name={name}_wire", "rate=48000")
        module = self.ctl("load-module", "module-remap-source", f"source_name={name}", f"master={name}_wire.monitor").strip()
        until(lambda: f"\t{name}\t" in self.ctl("list", "short", "sources"))
        path = tone(Path(TEMP, f"{name}-{os.getpid()}-{high}.raw"), high)
        play = ["pacat", "--playback", "-d", f"{name}_wire", "--raw", "--format=float32le", "--rate=48000", "--channels=1", str(path)]
        start(play, self.env, **self.quiet)
        # In PulseAudio a wire hands on two seconds at once when nobody was at its end before, which no microphone does.
        start(["parec", "-d", f"{name}_wire.monitor", "--latency-msec=20"], self.env, **self.quiet)
        time.sleep(0.5 if self.kind == "pipewire" else 2.5)
        return module

    def used(self):
        """How many record at this moment, as the server sees it."""
        return self.ctl("list", "source-outputs").count('application.name = "MootStone"')


def hears(look, high, seconds=2.0):
    """What came within a while: as much as there should be, and as high. These servers have no right to go before other
    programs, so on a busy computer they lose some of it. Then it is listened to again."""
    for left in (2, 1, 0):
        look.ask("heard", "heard")
        begun = time.monotonic()
        time.sleep(seconds)
        samples, turns, loud, level = look.ask("heard", "heard").split()[1:]
        took = time.monotonic() - begun
        rate, is_ = int(samples) / took, int(turns) / (int(samples) / 16000) if int(samples) else 0
        print(f"  {rate:.0f} in a second, {is_:.1f} Hz, {loud} loud, level {level}")
        if abs(rate / 16000 - 1) < 0.05 and abs(is_ / high - 1) < 0.01 and float(loud) > 0.1 and float(level) > 0.5:
            return
        assert left, "it did not hear what was played"


def sound(kind="pipewire"):
    s = Sound(kind)
    look = Look(s.env)
    # Nothing but speakers.
    s.ctl("load-module", "module-null-sink", "sink_name=speakers")
    s.ctl("set-default-sink", "speakers")
    time.sleep(0.5)
    print(f"  {kind}: without a microphone the usual one is", s.ctl("get-default-source").strip())
    assert look.ask("open", "open") == "open 0 There is no microphone."

    s.microphone("one", 440)
    s.ctl("set-default-source", "one")
    for _ in range(3):
        assert look.ask("open", "open") == "open 1 "
        time.sleep(0.3)
        hears(look, 440)
        assert s.used() == 1
        look.ask("close", "shut")
        until(lambda: s.used() == 0, 1)

    # Another one while it runs.
    assert look.ask("open", "open") == "open 1 "
    two = s.microphone("two", 880)
    s.ctl("set-default-source", "two")
    time.sleep(1.5)
    hears(look, 880)
    s.ctl("set-default-source", "one")
    time.sleep(1.5)
    hears(look, 440)
    # The one in use is pulled out, and the other one is there.
    s.ctl("set-default-source", "two")
    time.sleep(1.5)
    s.ctl("unload-module", two)
    time.sleep(2)
    print(f"  {kind}: after it was pulled out the usual one is", s.ctl("get-default-source").strip())
    if s.ctl("get-default-source").strip() == "one":
        hears(look, 440)
    else:
        until(lambda: look.last("closed"))
        assert look.last("closed") == "There is no microphone.", look.last("closed")
        s.ctl("set-default-source", "one")
        assert look.ask("open", "open") == "open 1 "

    # The screen is locked while it hears.
    login = {"to": "org.freedesktop.login1", "at": "/org/freedesktop/login1/session/auto"}
    s.desktop.hand("Lock", "true", **login)
    until(lambda: look.last("closed") and "locked" in look.last("closed"), 1)
    assert "locked" in look.ask("open", "open")
    s.desktop.hand("Lock", "false", **login)
    time.sleep(0.2)
    assert look.ask("open", "open") == "open 1 "
    s.desktop.hand("Sleep", "true", to="org.freedesktop.login1", at="/org/freedesktop/login1")
    until(lambda: "sleep" in look.last("closed"), 1)
    s.desktop.hand("Sleep", "false", to="org.freedesktop.login1", at="/org/freedesktop/login1")
    time.sleep(0.2)

    # The server hangs: opening says so, and does not wait for ever. Then it goes away while it hears.
    os.killpg(s.server.pid, signal.SIGSTOP)
    assert "does not answer" in look.ask("open", "open", 20)
    os.killpg(s.server.pid, signal.SIGCONT)
    assert look.ask("open", "open") == "open 1 "
    time.sleep(0.3)
    look.lines.clear()
    os.killpg(s.server.pid, signal.SIGKILL)
    s.server.wait()
    until(lambda: look.last("closed"))
    print("  the server is gone:", look.last("closed"))
    assert look.ask("open", "open").startswith("open 0 The microphone could not be started")
    s.serve()
    s.microphone("one", 440)
    s.ctl("set-default-source", "one")
    assert look.ask("open", "open") == "open 1 "
    time.sleep(0.3)
    hears(look, 440)
    look.quit()


def pulse():
    sound("pulseaudio")


if __name__ == "__main__":
    PROGRAM, what = os.path.realpath(sys.argv[1]), sys.argv[2]
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as TEMP:
        try:
            {"x11": x11, "portal": portal, "notices": notices, "sound": sound, "pulse": pulse}[what]()
        finally:
            end_all()
    print(f"{what}: well")
