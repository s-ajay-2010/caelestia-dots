"""The resident app: watches the clock and opens the window when it's time."""

import os
import signal
import sys
from datetime import datetime
from pathlib import Path

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, Gdk, Gio, GLib, Gtk  # noqa: E402

from . import hypr  # noqa: E402
from .nag import Nag, Nagger  # noqa: E402
from .store import Store, load_config  # noqa: E402
from .window import CheckInWindow, long_date, minutes_text  # noqa: E402

APP_ID = "io.github.s_ajay_2010.DailyTracker"
# Checked against the wall clock, so waking from sleep is noticed right away.
CHECK_EVERY_SECONDS = 15


class App(Adw.Application):
    def __init__(self, resident: bool):
        # A test data folder gets its own id, so it never talks to the real one.
        app_id = APP_ID + (".Test" if os.environ.get("DAILY_TRACKER_DATA") else "")
        super().__init__(application_id=app_id, flags=Gio.ApplicationFlags.DEFAULT_FLAGS)
        self.resident = resident
        self.skip_activate = resident
        self.window: CheckInWindow | None = None

    def do_startup(self):
        Adw.Application.do_startup(self)
        css = Gtk.CssProvider()
        css.load_from_path(str(Path(__file__).with_name("style.css")))
        Gtk.StyleContext.add_provider_for_display(
            Gdk.Display.get_default(), css, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
        )
        self.nagger = Nagger(Store(), load_config())
        for signum in (signal.SIGTERM, signal.SIGINT):
            GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signum, self._terminate)
        if self.resident:
            self.hold()
            self.check()
            GLib.timeout_add_seconds(CHECK_EVERY_SECONDS, self.check)

    def do_activate(self):
        # Starting the background service activates once. That isn't you asking.
        if self.skip_activate:
            self.skip_activate = False
            return
        self.open(self.nagger.current(datetime.now()), take_focus=True)

    def check(self) -> bool:
        now = datetime.now()
        if self.window:
            before = self.window.nag
            nag = self.nagger.current(now)
            self.window.update_nag(nag)
            if nag != before:
                self.nag_changed()
        elif nag := self.nagger.should_pop_up(now):
            self.open(nag, take_focus=False)
            self.notify(nag)
        return GLib.SOURCE_CONTINUE

    def open(self, nag: Nag | None, take_focus: bool) -> None:
        if self.window is None:
            hypr.prepare(self.get_application_id(), take_focus)
            self.window = CheckInWindow(self, self.nagger)
        self.window.show_for(nag)
        self._bring_up(take_focus)

    def _bring_up(self, take_focus: bool, tries: int = 20) -> None:
        """The compositor needs a moment to know about a new window."""

        def attempt():
            nonlocal tries
            tries -= 1
            if self.window is None or tries < 0:
                return GLib.SOURCE_REMOVE
            nag = self.window.nag
            on_top = bool(nag and nag.overdue)
            done = hypr.bring_up(self.get_application_id(), on_top, take_focus)
            return GLib.SOURCE_REMOVE if done else GLib.SOURCE_CONTINUE

        GLib.timeout_add(100, attempt)

    def nag_changed(self) -> None:
        """Pin or unpin an open window after its nag appeared or was settled."""
        self._bring_up(take_focus=False)

    def notify(self, nag: Nag) -> None:
        if nag.overdue:
            title, body = "You didn’t write yesterday", f"{long_date(nag.day)} is still blank."
        else:
            title, body = "How was today?", "Four questions, then you’re done."
        note = Gio.Notification.new(title)
        note.set_body(body)
        if nag.overdue:
            note.set_priority(Gio.NotificationPriority.HIGH)
        self.send_notification("check-in", note)

    def window_closed(self, nag: Nag | None) -> None:
        self.window = None
        self.withdraw_notification("check-in")
        if nag and not self.nagger.store.is_written(nag.day):
            minutes = self.nagger.dismiss(nag, datetime.now())
            print(f"{nag.day} still blank, back in {minutes_text(minutes)}", flush=True)

    def _terminate(self) -> bool:
        """Logging out or restarting is not a dismissal, but do keep the draft."""
        if self.window:
            self.window.flush_draft()
        self.quit()
        return GLib.SOURCE_REMOVE


def print_status() -> None:
    now = datetime.now()
    nagger = Nagger(Store(), load_config())
    today = nagger.today(now)
    nag = nagger.current(now)
    print(f"Today:   {long_date(today)}, {'written' if nagger.store.is_written(today) else 'blank'}")
    print(f"Streak:  {nagger.store.streak(today)}")
    if nag:
        print(f"Nagging: {long_date(nag.day)}{' (overdue)' if nag.overdue else ''}")
    print(f"Entries: {nagger.store.root / 'entries'}")


def main() -> int:
    args = sys.argv[1:]
    if args == ["status"]:
        print_status()
        return 0
    if args not in ([], ["--background"]):
        print("usage: daily-tracker [status | --background]\n")
        print("  (nothing)     open the check-in window")
        print("  status        print today, streak and what is overdue")
        print("  --background  watch the clock and pop up (the service runs this)")
        return 0 if args in (["-h"], ["--help"]) else 2
    background = bool(args)
    app = App(resident=background)
    if background:
        app.register(None)
        if app.get_is_remote():
            print("Already running.")
            return 0
    return app.run([sys.argv[0]])
