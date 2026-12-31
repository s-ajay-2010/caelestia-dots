"""Decides what to nag about and when. No UI in here, so it can be tested."""

from dataclasses import dataclass
from datetime import date, datetime, timedelta

from .store import Store


def long_date(day: date) -> str:
    return f"{day:%A} {day.day} {day:%B}"


@dataclass(frozen=True)
class Nag:
    day: date
    overdue: bool


class Nagger:
    def __init__(self, store: Store, config: dict):
        self.store = store
        self.config = config
        self.store.start_date(self.today(datetime.now()))

    def today(self, now: datetime) -> date:
        return (now - timedelta(hours=self.config["day_start_hour"])).date()

    def open_day(self, now: datetime) -> date:
        """Today, or the first tracked day if that is still ahead."""
        today = self.today(now)
        return max(today, self.store.start_date(today))

    def current(self, now: datetime) -> Nag | None:
        """The day that needs writing right now, ignoring any snooze."""
        today = self.today(now)
        yesterday = today - timedelta(days=1)
        start = self.store.start_date(today)
        if yesterday >= start and not self.store.is_written(yesterday):
            return Nag(yesterday, overdue=True)
        ask_at = datetime.combine(today, datetime.min.time()).replace(
            hour=self.config["checkin_hour"]
        )
        # A check-in hour before the day start means "after midnight".
        if self.config["checkin_hour"] < self.config["day_start_hour"]:
            ask_at += timedelta(days=1)
        if today >= start and now >= ask_at and not self.store.is_written(today):
            return Nag(today, overdue=False)
        return None

    def _snooze(self, nag: Nag) -> dict:
        """The stored snooze, if it belongs to this exact nag."""
        snooze = self.store.state().get("snooze")
        if (
            isinstance(snooze, dict)
            and snooze.get("day") == nag.day.isoformat()
            and snooze.get("overdue") == nag.overdue
        ):
            return snooze
        return {}

    def should_pop_up(self, now: datetime) -> Nag | None:
        nag = self.current(now)
        if nag is None:
            return None
        try:
            until = datetime.fromisoformat(self._snooze(nag)["until"])
        except (KeyError, TypeError, ValueError):
            return nag
        # If the clock was moved back, don't stay quiet for hours.
        longest = max(self._steps(nag))
        if now >= until or until - now > timedelta(minutes=longest):
            return nag
        return None

    def _steps(self, nag: Nag) -> list:
        return self.config["overdue_snooze_minutes" if nag.overdue else "evening_snooze_minutes"]

    def dismissals(self, nag: Nag) -> int:
        count = self._snooze(nag).get("count", 0)
        return count if type(count) is int else 0

    def next_snooze(self, nag: Nag) -> float:
        steps = self._steps(nag)
        return steps[min(self.dismissals(nag), len(steps) - 1)]

    def dismiss(self, nag: Nag, now: datetime) -> float:
        """Record that the window was closed. Returns minutes until it is back."""
        minutes = self.next_snooze(nag)
        state = self.store.state()
        state["snooze"] = {
            "day": nag.day.isoformat(),
            "overdue": nag.overdue,
            "count": self.dismissals(nag) + 1,
            "until": (now + timedelta(minutes=minutes)).isoformat(),
        }
        self.store.write_state(state)
        return minutes
