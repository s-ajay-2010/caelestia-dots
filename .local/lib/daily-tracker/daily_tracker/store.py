"""Entries, drafts and state, kept as plain JSON files outside the repo."""

import json
import os
from datetime import date, datetime, timedelta
from pathlib import Path

FIELDS = ("did", "learnt", "missed", "fucked_up")

DEFAULT_CONFIG = {
    # A "day" ends at this hour, so 1 AM still counts as the night before.
    "day_start_hour": 4,
    # When to ask about today.
    "checkin_hour": 21,
    # Minutes until the evening prompt returns after you close it.
    "evening_snooze_minutes": [60],
    # Same for an overdue day. The last value repeats until you write it.
    "overdue_snooze_minutes": [15, 10, 5, 3, 1],
}


def data_dir() -> Path:
    if override := os.environ.get("DAILY_TRACKER_DATA"):
        return Path(override)
    base = os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share"
    return Path(base) / "daily-tracker"


def config_path() -> Path:
    if override := os.environ.get("DAILY_TRACKER_DATA"):
        return Path(override) / "config.json"
    base = os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config"
    return Path(base) / "daily-tracker" / "config.json"


def load_config(path: Path | None = None) -> dict:
    """Defaults overlaid with the user's file. Bad values fall back to defaults."""
    config = dict(DEFAULT_CONFIG)
    user = _read_json(path or config_path())
    for key in ("day_start_hour", "checkin_hour"):
        value = user.get(key)
        if type(value) is int and 0 <= value <= 23:
            config[key] = value
    for key in ("evening_snooze_minutes", "overdue_snooze_minutes"):
        value = user.get(key)
        if (
            isinstance(value, list)
            and value
            and all(type(v) in (int, float) and v > 0 for v in value)
        ):
            config[key] = value
    return config


def _read_json(path: Path) -> dict:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}
    return data if isinstance(data, dict) else {}


def _write_json(path: Path, data: dict) -> None:
    """Write through a temp file, so a crash can never truncate an entry."""
    path.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    tmp = path.with_suffix(".tmp")
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8") as handle:
        json.dump(data, handle, indent=2, ensure_ascii=False)
        handle.flush()
        os.fsync(handle.fileno())
    os.replace(tmp, path)


def blank_fields(answers: dict) -> list[str]:
    return [f for f in FIELDS if not str(answers.get(f, "")).strip()]


class Store:
    def __init__(self, root: Path | None = None):
        self.root = Path(root) if root else data_dir()
        self.root.mkdir(parents=True, exist_ok=True, mode=0o700)

    def _entry(self, day: date) -> Path:
        return self.root / "entries" / f"{day.isoformat()}.json"

    def _draft(self, day: date) -> Path:
        return self.root / "drafts" / f"{day.isoformat()}.json"

    # Entries

    def entry(self, day: date) -> dict:
        return _read_json(self._entry(day))

    def is_written(self, day: date) -> bool:
        return not blank_fields(self.entry(day))

    def save(self, day: date, answers: dict, now: datetime | None = None) -> None:
        if blank := blank_fields(answers):
            raise ValueError(f"Still blank: {', '.join(blank)}")
        record = {f: answers[f].strip() for f in FIELDS}
        stamp = (now or datetime.now()).isoformat(timespec="seconds")
        _write_json(self._entry(day), {"date": day.isoformat(), **record, "saved_at": stamp})
        self._draft(day).unlink(missing_ok=True)

    # Drafts

    def save_draft(self, day: date, answers: dict) -> None:
        """Keep unsaved text. A draft identical to the saved entry is dropped."""
        current = {f: answers.get(f, "") for f in FIELDS}
        saved = self.entry(day)
        if all(current[f].strip() == saved.get(f, "") for f in FIELDS):
            self._draft(day).unlink(missing_ok=True)
        else:
            _write_json(self._draft(day), current)

    def answers(self, day: date) -> dict:
        """What the form should show: the draft if there is one, else the entry."""
        source = _read_json(self._draft(day)) or self.entry(day)
        return {f: str(source.get(f, "")) for f in FIELDS}

    # State

    def state(self) -> dict:
        return _read_json(self.root / "state.json")

    def write_state(self, state: dict) -> None:
        _write_json(self.root / "state.json", state)

    def start_date(self, today: date) -> date:
        """First day being tracked. Earlier days are never called missed."""
        state = self.state()
        try:
            return date.fromisoformat(state["start_date"])
        except (KeyError, TypeError, ValueError):
            self.write_state({**state, "start_date": today.isoformat()})
            return today

    def streak(self, today: date) -> int:
        """Written days in a row. Today only counts once it is written."""
        day = today if self.is_written(today) else today - timedelta(days=1)
        count = 0
        while self.is_written(day):
            count += 1
            day -= timedelta(days=1)
        return count
