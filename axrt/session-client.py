#!/usr/bin/env python3
"""Run DOpus as a client of the desktop session manager.

The session manager (mate-session, gnome-session) starts the programs of the
autostart with DESKTOP_AUTOSTART_ID set. A program that does not register
gets no notice when the user logs out: the X server goes away and DOpus
quits on the lost connection with an error. This launcher registers through
the org.gnome.SessionManager D-Bus interface, starts the command, and on
EndSession sends it SIGTERM and lets the session go on once it has quit (at
most END_WAIT seconds later). SIGTERM, SIGINT and SIGHUP sent to the
launcher go to the command.

usage: session-client.py <command> [arguments]
Exit status: that of the command, 128 + the signal number when a signal
ended it.
"""
import os
import signal
import subprocess
import sys

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

SM_NAME = "org.gnome.SessionManager"
SM_PATH = "/org/gnome/SessionManager"
CLIENT_IFACE = "org.gnome.SessionManager.ClientPrivate"
APP_ID = "dopus5-axrt"
END_WAIT = 10


def register(bus, startup_id):
    """Object path of the new session client, or None without a manager."""
    try:
        res = bus.call_sync(SM_NAME, SM_PATH, SM_NAME, "RegisterClient",
                            GLib.Variant("(ss)", (APP_ID, startup_id)),
                            GLib.VariantType("(o)"), Gio.DBusCallFlags.NONE, -1, None)
    except GLib.Error as err:
        print(f"session-client: not registered: {err.message}", file=sys.stderr)
        return None
    return res.unpack()[0]


def main():
    startup_id = os.environ.pop("DESKTOP_AUTOSTART_ID", "")
    lock_fd = os.environ.get("DOPUS_INSTANCE_LOCK_FD")
    if lock_fd:
        fd = int(lock_fd)
        os.set_inheritable(fd, False)
    try:
        bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    except GLib.Error:
        if lock_fd:
            os.set_inheritable(fd, True)
        os.execvp(sys.argv[1], sys.argv[1:])
    client = register(bus, startup_id)
    if lock_fd:
        try:
            child = subprocess.Popen(sys.argv[1:], pass_fds=(fd,))
        finally:
            os.close(fd)
    else:
        child = subprocess.Popen(sys.argv[1:])
    loop = GLib.MainLoop()
    state = {"status": 0, "ending": False}

    def call_client(method, args):
        # at the end of the session the bus may close before DOpus has quit
        if bus.is_closed():
            return
        try:
            bus.call_sync(SM_NAME, client, CLIENT_IFACE, method, args,
                          None, Gio.DBusCallFlags.NONE, -1, None)
        except GLib.Error as err:
            print(f"session-client: {method}: {err.message}", file=sys.stderr)

    def end_response():
        call_client("EndSessionResponse", GLib.Variant("(bs)", (True, "")))

    def terminate():
        if child.returncode is None:
            try:
                child.send_signal(signal.SIGTERM)
            except ProcessLookupError:
                pass

    def end_timeout():
        # the command did not quit in time: let the session end anyway
        if state["ending"]:
            state["ending"] = False
            end_response()
        return False

    def on_client_signal(_conn, _sender, _path, _iface, name, _params):
        if name == "QueryEndSession":
            end_response()
        elif name == "EndSession":
            state["ending"] = True
            terminate()
            GLib.timeout_add_seconds(END_WAIT, end_timeout)
        elif name == "Stop":
            terminate()

    def on_exit(_pid, status):
        child.returncode = os.waitstatus_to_exitcode(status)
        code = child.returncode
        state["status"] = 128 - code if code < 0 else code
        if client:
            if state["ending"]:
                state["ending"] = False
                end_response()
            else:
                # quit by the user: the session goes on without it
                try:
                    bus.call_sync(SM_NAME, SM_PATH, SM_NAME, "UnregisterClient",
                                  GLib.Variant("(o)", (client,)), None,
                                  Gio.DBusCallFlags.NONE, -1, None)
                except GLib.Error:
                    pass
        loop.quit()

    def forward(signum):
        def handler():
            if child.returncode is None:
                child.send_signal(signum)
            return True
        return handler

    if client:
        bus.signal_subscribe(SM_NAME, CLIENT_IFACE, None, client, None,
                             Gio.DBusSignalFlags.NONE, on_client_signal)
    GLib.child_watch_add(GLib.PRIORITY_DEFAULT, child.pid, on_exit)
    for signum in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        GLib.unix_signal_add(GLib.PRIORITY_HIGH, signum, forward(signum))
    loop.run()
    return state["status"]


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print("usage: session-client.py <command> [arguments]", file=sys.stderr)
        sys.exit(2)
    sys.exit(main())
