"""The check-in window: a month on the left, one day's questions on the right."""

import calendar
from datetime import date, datetime

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, Gdk, GLib, Gtk  # noqa: E402

from .nag import Nag, Nagger  # noqa: E402
from .store import FIELDS, blank_fields  # noqa: E402

QUESTIONS = {
    "did": "What did you do?",
    "learnt": "What did you learn?",
    "missed": "What did you miss?",
    "fucked_up": "What did you fuck up?",
}
# Some days nothing went wrong. The other two always deserve a real answer.
CAN_BE_NOTHING = ("missed", "fucked_up")


def long_date(day: date) -> str:
    return f"{day:%A} {day.day} {day:%B}"


def minutes_text(minutes: float) -> str:
    if minutes == 60:
        return "an hour"
    return "1 minute" if minutes == 1 else f"{minutes:g} minutes"


class Answer(Gtk.Box):
    """One question and its text box."""

    def __init__(self, field: str, on_change):
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        self.field = field
        head = Gtk.Box(spacing=8)
        label = Gtk.Label(label=QUESTIONS[field], xalign=0, hexpand=True)
        label.add_css_class("dt-question")
        head.append(label)
        if field in CAN_BE_NOTHING:
            nothing = Gtk.Button(label="Nothing", valign=Gtk.Align.CENTER)
            nothing.add_css_class("flat")
            nothing.set_tooltip_text("Fill this in with “Nothing”")
            nothing.connect("clicked", lambda *_: self.set_text("Nothing"))
            head.append(nothing)
        self.append(head)

        self.view = Gtk.TextView(
            wrap_mode=Gtk.WrapMode.WORD_CHAR,
            accepts_tab=False,
            top_margin=9,
            bottom_margin=9,
            left_margin=11,
            right_margin=11,
        )
        self.view.update_property([Gtk.AccessibleProperty.LABEL], [QUESTIONS[field]])
        self.scroll = Gtk.ScrolledWindow(child=self.view, vexpand=True, min_content_height=58)
        self.scroll.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        self.scroll.add_css_class("dt-answer")
        self.append(self.scroll)
        self.view.get_buffer().connect("changed", self._changed, on_change)

    def _changed(self, _buffer, on_change):
        self.scroll.remove_css_class("blank")
        on_change()

    def text(self) -> str:
        buffer = self.view.get_buffer()
        return buffer.get_text(buffer.get_start_iter(), buffer.get_end_iter(), False)

    def set_text(self, text: str) -> None:
        self.view.get_buffer().set_text(text)


class CheckInWindow(Adw.ApplicationWindow):
    def __init__(self, app, nagger: Nagger):
        super().__init__(application=app, title="Daily Tracker")
        self.set_default_size(960, 700)
        self.set_size_request(820, 600)
        self.nagger = nagger
        self.store = nagger.store
        self.nag: Nag | None = None
        self.day = nagger.today(datetime.now())
        self.month = self.day.replace(day=1)
        self.loading = False
        self.draft_timer = 0
        self.hide_timer = 0

        self.banner = Adw.Banner(button_label="Write it now")
        self.banner.connect("button-clicked", lambda *_: self.nag and self.open_day(self.nag.day))

        body = Gtk.Box()
        body.append(self._build_side())
        body.append(self._build_main())
        view = Adw.ToolbarView()
        view.add_top_bar(Adw.HeaderBar())
        view.add_top_bar(self.banner)
        view.set_content(body)
        self.toasts = Adw.ToastOverlay(child=view)
        self.set_content(self.toasts)

        keys = Gtk.EventControllerKey(propagation_phase=Gtk.PropagationPhase.CAPTURE)
        keys.connect("key-pressed", self._on_key)
        self.add_controller(keys)
        self.connect("close-request", self._on_close)

    # Layout

    def _build_side(self) -> Gtk.Widget:
        side = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=14, hexpand=False)
        side.add_css_class("dt-side")

        nav = Gtk.Box(spacing=4)
        self.month_label = Gtk.Label(xalign=0, hexpand=True)
        self.month_label.add_css_class("dt-month")
        nav.append(self.month_label)
        for icon, step, tip in (
            ("go-previous-symbolic", -1, "Previous month"),
            ("go-next-symbolic", 1, "Next month"),
        ):
            button = Gtk.Button(icon_name=icon, tooltip_text=tip)
            button.add_css_class("flat")
            button.connect("clicked", lambda _b, s=step: self._move_month(s))
            nav.append(button)
            if step == 1:
                self.next_month = button
        side.append(nav)

        self.grid = Gtk.Grid(row_spacing=7, column_spacing=7)
        side.append(self.grid)

        side.append(Gtk.Box(vexpand=True))
        self.streak_label = Gtk.Label(xalign=0)
        self.streak_label.add_css_class("dt-streak")
        side.append(self.streak_label)
        self.streak_note = Gtk.Label(xalign=0, wrap=True, max_width_chars=30)
        self.streak_note.add_css_class("dt-note")
        side.append(self.streak_note)
        return side

    def _build_main(self) -> Gtk.Widget:
        main = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=14, hexpand=True)
        main.add_css_class("dt-main")

        heading = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2)
        self.date_label = Gtk.Label(xalign=0)
        self.date_label.add_css_class("dt-date")
        self.date_note = Gtk.Label(xalign=0, wrap=True)
        self.date_note.add_css_class("dt-note")
        heading.append(self.date_label)
        heading.append(self.date_note)
        main.append(heading)

        self.answers = {f: Answer(f, self._on_edit) for f in FIELDS}
        for answer in self.answers.values():
            main.append(answer)

        foot = Gtk.Box(spacing=12)
        self.problem = Gtk.Label(xalign=0, hexpand=True, wrap=True)
        self.problem.add_css_class("dt-problem")
        foot.append(self.problem)
        self.save_button = Gtk.Button(label="Save day", tooltip_text="Ctrl+Enter")
        self.save_button.add_css_class("suggested-action")
        self.save_button.add_css_class("pill")
        self.save_button.connect("clicked", lambda *_: self.save())
        foot.append(self.save_button)
        main.append(foot)
        return main

    # Showing things

    def show_for(self, nag: Nag | None) -> None:
        """Open on the day being nagged about, or on today."""
        if self.hide_timer:
            GLib.source_remove(self.hide_timer)
            self.hide_timer = 0
        self.nag = nag
        self.open_day(nag.day if nag else self.nagger.today(datetime.now()))
        self.present()

    def update_nag(self, nag: Nag | None) -> None:
        """The clock moved on while the window was already open."""
        if nag != self.nag:
            self.nag = nag
            self.refresh()

    def open_day(self, day: date) -> None:
        self.flush_draft()
        self.day = day
        self.month = day.replace(day=1)
        self.loading = True
        for field, text in self.store.answers(day).items():
            self.answers[field].set_text(text)
            self.answers[field].scroll.remove_css_class("blank")
        self.loading = False
        self.problem.set_label("")
        self.refresh()
        blank = blank_fields(self.current_answers())
        self.answers[blank[0] if blank else FIELDS[0]].view.grab_focus()

    def refresh(self) -> None:
        today = self.nagger.today(datetime.now())
        written = self.store.is_written(self.day)
        overdue = bool(self.nag and self.nag.overdue and self.nag.day == self.day)

        self.date_label.set_label(long_date(self.day))
        if overdue:
            self.date_label.add_css_class("overdue")
            again = minutes_text(self.nagger.next_snooze(self.nag))
            closed = self.nagger.dismissals(self.nag)
            note = "You didn’t write yesterday."
            if closed:
                note += f" Closed {closed} {'time' if closed == 1 else 'times'} so far."
            note += f" Close it now and it’s back in {again}."
        else:
            self.date_label.remove_css_class("overdue")
            if written:
                note = "Written. You can still change it."
            elif self.day == today:
                note = "Today, still open."
            else:
                note = "Nothing written for this day."
        self.date_note.set_label(note)

        other = self.nag if self.nag and self.nag.day != self.day else None
        if other:
            self.banner.set_title(f"{long_date(other.day)} is still blank")
        self.banner.set_revealed(other is not None)

        streak = self.store.streak(today)
        self.streak_label.set_label(str(streak))
        if streak:
            self.streak_note.set_label(f"{'day' if streak == 1 else 'days'} written in a row")
        else:
            self.streak_note.set_label("days in a row. Write one to start a streak.")
        self._draw_month(today)

    def _draw_month(self, today: date) -> None:
        while child := self.grid.get_first_child():
            self.grid.remove(child)
        self.month_label.set_label(f"{self.month:%B %Y}")
        self.next_month.set_sensitive(self.month < today.replace(day=1))
        for column, name in enumerate(calendar.day_abbr):
            label = Gtk.Label(label=name)
            label.add_css_class("dt-weekday")
            self.grid.attach(label, column, 0, 1, 1)
        start = self.store.start_date(today)
        weeks = calendar.monthcalendar(self.month.year, self.month.month)
        for row, week in enumerate(weeks, 1):
            for column, number in enumerate(week):
                if not number:
                    continue
                day = self.month.replace(day=number)
                button = Gtk.Button(label=str(number), sensitive=day <= today)
                button.add_css_class("dt-day")
                state = "not tracked"
                if self.store.is_written(day):
                    button.add_css_class("written")
                    state = "written"
                elif start <= day < today:
                    button.add_css_class("missed")
                    state = "missed"
                elif day == today:
                    state = "today"
                if day == today:
                    button.add_css_class("today")
                if day == self.day:
                    button.add_css_class("selected")
                if day <= today:
                    button.set_tooltip_text(f"{long_date(day)}, {state}")
                button.connect("clicked", lambda _b, d=day: self.open_day(d))
                self.grid.attach(button, column, row, 1, 1)

    def _move_month(self, step: int) -> None:
        index = self.month.year * 12 + self.month.month - 1 + step
        self.month = date(index // 12, index % 12 + 1, 1)
        self._draw_month(self.nagger.today(datetime.now()))

    # Writing

    def current_answers(self) -> dict:
        return {field: answer.text() for field, answer in self.answers.items()}

    def _on_edit(self) -> None:
        if self.loading:
            return
        self.problem.set_label("")
        if not self.draft_timer:
            self.draft_timer = GLib.timeout_add(800, self._draft_tick)

    def _draft_tick(self) -> bool:
        self.draft_timer = 0
        self.store.save_draft(self.day, self.current_answers())
        return GLib.SOURCE_REMOVE

    def flush_draft(self) -> None:
        if self.draft_timer:
            GLib.source_remove(self.draft_timer)
            self._draft_tick()

    def save(self) -> None:
        answers = self.current_answers()
        if blank := blank_fields(answers):
            for field in blank:
                self.answers[field].scroll.add_css_class("blank")
            count = len(blank)
            self.problem.set_label(
                "One answer is still blank." if count == 1 else f"{count} answers are still blank."
            )
            self.answers[blank[0]].view.grab_focus()
            return
        if self.draft_timer:
            GLib.source_remove(self.draft_timer)
            self.draft_timer = 0
        try:
            self.store.save(self.day, answers)
        except OSError as error:
            self.problem.set_label(f"Couldn’t save: {error.strerror}. Your text is still here.")
            return

        was_nagging = self.nag is not None
        self.nag = self.nagger.current(datetime.now())
        self.toasts.add_toast(Adw.Toast(title=f"{long_date(self.day)} saved", timeout=2))
        self.refresh()
        self.get_application().nag_changed()
        # It interrupted you, so once satisfied it gets out of the way by itself.
        if was_nagging and self.nag is None:
            self.hide_timer = GLib.timeout_add(1800, self._hide)

    def _hide(self) -> bool:
        self.hide_timer = 0
        self.close()
        return GLib.SOURCE_REMOVE

    def _on_key(self, _controller, key, _code, state) -> bool:
        if key in (Gdk.KEY_Return, Gdk.KEY_KP_Enter) and state & Gdk.ModifierType.CONTROL_MASK:
            self.save()
            return True
        if key == Gdk.KEY_Escape:
            self.close()
            return True
        return False

    def _on_close(self, *_args) -> bool:
        self.flush_draft()
        if self.hide_timer:
            GLib.source_remove(self.hide_timer)
            self.hide_timer = 0
        self.get_application().window_closed(self.nag)
        return False
