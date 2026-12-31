"""Command line. GTK is only loaded when a window is needed, so `status` is quick."""

import json
import sys
from datetime import datetime

from .nag import Nagger, long_date
from .store import Store, load_config

USAGE = """usage: daily-tracker [status [--json] | --background]

  (nothing)      open the check-in window
  status         print today, streak and what is overdue
  status --json  the same, for bars and widgets
  --background   watch the clock and pop up (the service runs this)"""


def status(nagger: Nagger, now: datetime) -> dict:
    today = nagger.today(now)
    nag = nagger.current(now)
    overdue = bool(nag and nag.overdue)
    # The day to write next: an overdue one first, otherwise today.
    day = nag.day if nag else nagger.open_day(now)
    return {
        "day": day.isoformat(),
        "weekday": f"{day:%a}",
        "written": nagger.store.is_written(day),
        "overdue": overdue,
        "streak": nagger.store.streak(today),
    }


def print_status(as_json: bool) -> None:
    now = datetime.now()
    nagger = Nagger(Store(), load_config())
    if as_json:
        print(json.dumps(status(nagger, now)))
        return
    today = nagger.today(now)
    nag = nagger.current(now)
    print(f"Today:   {long_date(today)}, {'written' if nagger.store.is_written(today) else 'blank'}")
    print(f"Streak:  {nagger.store.streak(today)}")
    if nag:
        print(f"Nagging: {long_date(nag.day)}{' (overdue)' if nag.overdue else ''}")
    print(f"Entries: {nagger.store.root / 'entries'}")


def main() -> int:
    args = sys.argv[1:]
    if args in (["status"], ["status", "--json"]):
        print_status(as_json=len(args) == 2)
        return 0
    if args in ([], ["--background"]):
        from .app import run

        return run(background=bool(args))
    print(USAGE)
    return 0 if args in (["-h"], ["--help"]) else 2
