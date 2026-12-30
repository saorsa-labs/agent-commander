"""A pretend desktop on a private bus: the portal for shortcuts, the notices, the login and a screen saver.

The first word says how the portal behaves. linux_test.py tells it what to do through `test.Hand`.
"""

import sys

import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

DESKTOP = "/org/freedesktop/portal/desktop"
SHORTCUTS = "org.freedesktop.portal.GlobalShortcuts"
REQUEST = "org.freedesktop.portal.Request"
NOTICES = "org.freedesktop.Notifications"
HAND = "test.Hand"
how = sys.argv[1]
calls = []


class No(dbus.DBusException):
    _dbus_error_name = "org.freedesktop.portal.Error.NotAllowed"


class Unknown(dbus.DBusException):
    _dbus_error_name = "org.freedesktop.DBus.Error.UnknownMethod"


class At(dbus.service.Object):
    """What the portal makes for each request and each session."""

    @dbus.service.signal(REQUEST, signature="ua{sv}")
    def Response(self, code, results):
        pass

    @dbus.service.signal("org.freedesktop.portal.Session", signature="")
    def Closed(self):
        pass

    @dbus.service.method("org.freedesktop.portal.Session")
    def Close(self):
        calls.append("Close")


class Desktop(dbus.service.Object):
    session = None

    def answer(self, sender, options, code, results, late=30):
        path = f"{DESKTOP}/request/{sender[1:].replace('.', '_')}/{options['handle_token']}"
        at = At(self.connection, path)

        def tell():
            at.Response(dbus.UInt32(code), dbus.Dictionary(results, signature="sv"))
            at.remove_from_connection()

        GLib.timeout_add(late, tell)
        return dbus.ObjectPath(path)

    @dbus.service.method("org.freedesktop.host.portal.Registry", "sa{sv}", "")
    def Register(self, name, options):
        if how == "old":
            raise Unknown("no such method")
        calls.append(f"Register {name}")
        if how == "stranger":
            raise No("who are you")

    @dbus.service.method("org.freedesktop.DBus.Properties", "ss", "v", sender_keyword="sender")
    def Get(self, face, name, sender=None):
        if face != SHORTCUTS or how == "none":
            raise Unknown("no such interface")
        return dbus.UInt32(2)

    @dbus.service.method(SHORTCUTS, "a{sv}", "o", sender_keyword="sender")
    def CreateSession(self, options, sender=None):
        path = f"{DESKTOP}/session/{sender[1:].replace('.', '_')}/{options['session_handle_token']}"
        calls.append("CreateSession")
        self.session = At(self.connection, path)
        return self.answer(sender, options, 0, {"session_handle": path})

    @dbus.service.method(SHORTCUTS, "oa(sa{sv})sa{sv}", "o", sender_keyword="sender")
    def BindShortcuts(self, session, wanted, window, options, sender=None):
        calls.append("BindShortcuts " + " ".join(f"{name}={more['preferred_trigger']}" for name, more in wanted))
        given = dbus.Array(
            [(name, dbus.Dictionary({"description": more["description"], "trigger_description": self.trigger(name)}, signature="sv")) for name, more in wanted],
            signature="(sa{sv})",
        )
        if how == "silent":
            return dbus.ObjectPath(f"{DESKTOP}/request/x/y")
        if how == "refuse":
            return self.answer(sender, options, 1, {})
        if how == "fail":
            return self.answer(sender, options, 2, {})
        return self.answer(sender, options, 2 if how == "gnome48" else 0, {"shortcuts": given}, 1500 if how == "slow" else 30)

    def trigger(self, name):
        return "" if how == "nokeys" else {"talk": "Ctrl+Alt+Space", "send": "Ctrl+Alt+Return"}[name]

    @dbus.service.signal(SHORTCUTS, signature="osta{sv}")
    def Activated(self, session, name, time, options):
        pass

    @dbus.service.signal(SHORTCUTS, signature="osta{sv}")
    def Deactivated(self, session, name, time, options):
        pass

    @dbus.service.signal(SHORTCUTS, signature="oa(sa{sv})")
    def ShortcutsChanged(self, session, shortcuts):
        pass

    @dbus.service.method(HAND, "sb", "")
    def Press(self, name, down):
        (self.Activated if down else self.Deactivated)(self.session._object_path, name, dbus.UInt64(0), {})

    @dbus.service.method(HAND, "s", "")
    def Tap(self, name):
        self.Press(name, True)
        self.Press(name, False)

    # As GNOME does it when Ctrl goes up first: again and again, and then nothing, never that it went up.
    @dbus.service.method(HAND, "su", "")
    def Repeat(self, name, ms):
        self.Press(name, True)
        for at in range(500, ms, 33):
            GLib.timeout_add(at, lambda: self.Press(name, True))

    @dbus.service.method(HAND, "s", "")
    def Choose(self, keys):
        self.ShortcutsChanged(
            self.session._object_path,
            dbus.Array([("talk", dbus.Dictionary({"trigger_description": keys}, signature="sv"))], signature="(sa{sv})"),
        )

    @dbus.service.method(HAND, "", "")
    def EndSession(self):
        self.session.Closed()

    @dbus.service.method(HAND, "", "as")
    def Calls(self):
        return dbus.Array(calls, signature="s")

    @dbus.service.method(HAND, "", "")
    def Quit(self):
        GLib.idle_add(loop.quit)


class Notices(dbus.service.Object):
    last = 0

    @dbus.service.method(NOTICES, "", "as")
    def GetCapabilities(self):
        return ["actions", "body", "body-markup"]

    @dbus.service.method(NOTICES, "susssasa{sv}i", "u")
    def Notify(self, app, replaces, icon, title, words, actions, hints, time):
        if not replaces:
            self.last += 1
        said = ",".join(f"{k}={int(v)}" for k, v in sorted(hints.items()) if k != "desktop-entry")
        calls.append(f"Notify {replaces} {title}|{words}|{said}|{' '.join(actions)}")
        return dbus.UInt32(replaces or self.last)

    @dbus.service.method(NOTICES, "u", "")
    def CloseNotification(self, number):
        calls.append(f"CloseNotification {number}")

    @dbus.service.signal(NOTICES, signature="us")
    def ActionInvoked(self, number, name):
        pass

    @dbus.service.method(HAND, "", "")
    def Click(self):
        self.ActionInvoked(dbus.UInt32(self.last), "default")


class Login(dbus.service.Object):
    locked = False

    @dbus.service.method("org.freedesktop.DBus.Properties", "s", "a{sv}")
    def GetAll(self, face):
        return {"LockedHint": self.locked, "Active": True}

    @dbus.service.signal("org.freedesktop.DBus.Properties", signature="sa{sv}as")
    def PropertiesChanged(self, face, changed, unknown):
        pass

    @dbus.service.method(HAND, "b", "")
    def Lock(self, yes):
        self.locked = bool(yes)
        self.PropertiesChanged("org.freedesktop.login1.Session", {"LockedHint": self.locked}, [])


class Manager(dbus.service.Object):
    @dbus.service.signal("org.freedesktop.login1.Manager", signature="b")
    def PrepareForSleep(self, yes):
        pass

    @dbus.service.method(HAND, "b", "")
    def Sleep(self, yes):
        self.PrepareForSleep(yes)


class Saver(dbus.service.Object):
    covered = False

    @dbus.service.method("org.gnome.ScreenSaver", "", "b")
    def GetActive(self):
        return self.covered

    @dbus.service.signal("org.gnome.ScreenSaver", signature="b")
    def ActiveChanged(self, yes):
        pass

    @dbus.service.method(HAND, "b", "")
    def Cover(self, yes):
        self.covered = bool(yes)
        self.ActiveChanged(yes)


class KdeKeys(dbus.service.Object):
    """What KDE keeps the keys in. It answers with nothing to anything but four names."""

    kept = [] if how == "kde-no" else [([0x0C000020, 0, 0, 0],)]

    @dbus.service.method("org.kde.KGlobalAccel", "as", "a(ai)")
    def shortcutKeys(self, names):
        right = len(names) == 4 and list(names[:2]) == ["com.saorsalabs.mootstone", "talk"]
        return dbus.Array(self.kept if right else [], signature="(ai)")

    @dbus.service.method("org.kde.KGlobalAccel", "ss", "b")
    def unregister(self, app, name):
        calls.append(f"unregister {app} {name}")
        return True


DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
loop = GLib.MainLoop()
objects = [
    Desktop(bus, DESKTOP),
    Notices(bus, "/org/freedesktop/Notifications"),
    Login(bus, "/org/freedesktop/login1/session/auto"),
    Manager(bus, "/org/freedesktop/login1"),
    Saver(bus, "/org/gnome/ScreenSaver"),
    KdeKeys(bus, "/kglobalaccel"),
]
names = [dbus.service.BusName(n, bus) for n in ("org.freedesktop.portal.Desktop", NOTICES, "org.freedesktop.login1", "org.gnome.ScreenSaver", "org.kde.kglobalaccel")]
print("ready", flush=True)
loop.run()
