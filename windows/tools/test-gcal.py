"""Checks `caelestia gcal` against a stand-in for Google, in a home folder of its own. Nothing reaches the real one.
  python -I tools/test-gcal.py"""
import datetime as dt, http.server, json, os, pathlib, re, shutil, subprocess, tempfile, threading, urllib.parse, urllib.request

root = pathlib.Path(__file__).resolve().parent.parent
home = pathlib.Path(tempfile.mkdtemp(prefix="caelestia-gcal-"))
today = dt.date.today()
seen, tokens, broken = [], [], []


class Google(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def handle_any(self):
        path, _, query = self.path.partition("?")
        q = dict(urllib.parse.parse_qsl(query))
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()
        seen.append((self.command, path, q, body))
        status, out = 200, {}
        if path == "/token":
            form = dict(urllib.parse.parse_qsl(body))
            tokens.append(form)
            if form.get("refresh_token") == "revoked":
                status, out = 400, {"error": "invalid_grant"}
            else:
                out = {"access_token": f"access{len(tokens)}", "expires_in": 3600}
                if form["grant_type"] == "authorization_code":
                    out |= {"refresh_token": "refresh", "expires_in": 0}  # Over at once, so the next call renews it
        elif broken or self.headers["Authorization"] != f"Bearer access{len(tokens)}":
            status, out = 403, {"error": {"message": "no"}}
        elif path.endswith("/calendarList"):
            first = {"id": "me@example.com", "summary": "Me", "accessRole": "owner", "backgroundColor": "#123456", "selected": True}
            holidays = {"id": "a#holiday@group.v.calendar.google.com", "summary": "Holidays", "accessRole": "reader"}
            out = {"items": [holidays]} if q.get("pageToken") == "2" else {"items": [first], "nextPageToken": "2"}
        elif path == "/calendar/v3/calendars/me%40example.com/events":
            out = {"items": [
                {"id": "b", "summary": "Late", "start": {"dateTime": f"{today}T23:00:00Z"}, "end": {"dateTime": f"{today}T23:30:00Z"}, "recurringEventId": "x"},
                {"id": "a", "summary": "Früh", "htmlLink": "https://www.google.com/calendar/event?eid=1",
                 "start": {"dateTime": dt.datetime.combine(today, dt.time(9, 5)).astimezone().isoformat()},
                 "end": {"dateTime": dt.datetime.combine(today + dt.timedelta(1), dt.time(1)).astimezone().isoformat()}},
                {"id": "c", "status": "cancelled"}]}
        elif path == "/calendar/v3/calendars/a%23holiday%40group.v.calendar.google.com/events":
            out = {"items": [{"id": "h", "summary": "Trip", "start": {"date": str(today)}, "end": {"date": str(today + dt.timedelta(2))}}]}
        elif path.endswith("/users/@me/lists"):
            out = {"items": [{"id": "L1", "title": "My tasks"}]}
        elif path.endswith("/lists/L1/tasks") and self.command == "GET":
            out = {"items": [{"id": "t", "title": "Task", "due": f"{today}T00:00:00.000Z", "status": "completed"}, {"id": "u", "title": "No date"}]}
        elif self.command == "DELETE":
            status = 204
        self.send_response(status)
        self.end_headers()
        if status != 204:
            self.wfile.write(json.dumps(out).encode())

    do_GET = do_POST = do_DELETE = handle_any


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Google)
threading.Thread(target=server.serve_forever, daemon=True).start()
env = {k: v for k, v in os.environ.items() if not k.startswith("XDG_")} | {
    "CAELESTIA_HOME": home.as_posix(), "CAELESTIA_TEST_GOOGLE": f"http://127.0.0.1:{server.server_port}"}
command = [str(root / "build/bin/caelestia.exe"), "gcal"]


def run(*args):
    return subprocess.run(command + list(args), env=env, capture_output=True, text=True, encoding="utf-8", timeout=30)


def cache():
    return json.loads((home / ".cache/gcal.json").read_text("utf-8"))


def check(name, ok, detail=""):
    print("ok  " if ok else "FAIL", name, "" if ok else detail)
    failures.append(name) if not ok else None


failures = []
try:
    run("sync")
    check("without a client", cache()["error"] == "Google Calendar isn't set up", cache())
    (home / ".config/caelestia/gcal").mkdir(parents=True)
    (home / ".config/caelestia/gcal/client_secret.json").write_text(json.dumps({"installed": {"client_id": "id", "client_secret": "secret"}}))
    run()
    check("without a sign-in", cache()["error"] == "Not signed in to Google", cache())

    auth = subprocess.Popen(command + ["auth"], env=env, stdout=subprocess.PIPE, text=True)
    auth.stdout.readline()
    q = dict(urllib.parse.parse_qsl(urllib.parse.urlparse(auth.stdout.readline().strip()).query))
    urllib.request.urlopen(q["redirect_uri"] + "/?state=wrong&code=evil").read()
    urllib.request.urlopen(q["redirect_uri"] + f"/?state={q['state']}&code=4%2Fcode").read()
    auth.communicate(timeout=30)
    check("signs in", auth.returncode == 0 and tokens[0]["code"] == "4/code", tokens)
    import base64, hashlib
    challenge = base64.urlsafe_b64encode(hashlib.sha256(tokens[0]["code_verifier"].encode()).digest()).rstrip(b"=").decode()
    check("proves who asked", challenge == q["code_challenge"])
    check("renews the sign-in", tokens[1].get("refresh_token") == "refresh", tokens)
    check("sign-in is encrypted", b"refresh" not in (home / ".local/state/caelestia/gcal-token.dat").read_bytes())

    data = cache()
    day = data["days"][str(today)]
    check("order of the day", [i["title"] for i in day if i["title"] != "Late"] == ["Task", "Trip", "Früh"], day)
    trip, early, task = (next(i for i in day if i["id"] == id) for id in ("h", "a", "t"))
    check("past midnight", (early["start"], early["startMin"], early["endMin"]) == ("09:05", 545, 1440), early)
    check("both days of the trip", data["days"][str(today + dt.timedelta(1))][0]["title"] == "Trip" and not trip["canEdit"])
    late = dt.datetime.fromisoformat(f"{today}T23:00:00+00:00").astimezone()
    found = next(i for i in data["days"][str(late.date())] if i["id"] == "b")
    check("local time", found["start"] == late.strftime("%H:%M") and found["recurring"] and found["canEdit"], found)
    check("done task", task["done"] and task["listId"] == "L1" and "error" in data and data["error"] is None, task)

    def last(method):
        return next(s for s in reversed(seen) if s[0] == method and s[1] != "/token")

    run("add-event", "2026-12-31", "Party & more", "9:00", "10:30")
    body = json.loads(last("POST")[3])
    offset = dt.datetime(2026, 12, 31, 9).astimezone().isoformat()
    check("adds an event", body["summary"] == "Party & more" and dt.datetime.fromisoformat(body["start"]["dateTime"]) == dt.datetime.fromisoformat(offset), body)
    run("add-event", "2026-12-31", "New year", "23:30")
    check("an hour without an end", json.loads(last("POST")[3])["end"]["dateTime"].startswith("2027-01-01T00:30"))
    run("add-event", "2026-12-31", "All day")
    check("all day", json.loads(last("POST")[3])["end"] == {"date": "2027-01-01"})
    run("add-task", "2026-12-31", "Buy")
    check("adds a task", json.loads(last("POST")[3]) == {"title": "Buy", "due": "2026-12-31T00:00:00.000Z"})
    run("delete-event", "a#holiday@group.v.calendar.google.com", "h")
    check("deletes an event", last("DELETE")[1] == "/calendar/v3/calendars/a%23holiday%40group.v.calendar.google.com/events/h", last("DELETE"))
    run("delete-task", "L1", "t")
    check("deletes a task", last("DELETE")[1] == "/tasks/v1/lists/L1/tasks/t")
    count = len(seen)
    check("no odd times", run("add-event", "2026-12-31", "x", "25:00").returncode == 1 and
          not any(s[0] == "POST" and s[1] != "/token" for s in seen[count:]))
    broken.append(True)
    run("sync")
    check("keeps the days when Google fails", cache()["error"] == "Google API error 403" and str(today) in cache()["days"], cache())
finally:
    server.shutdown()
    shutil.rmtree(home, ignore_errors=True)
print(f"{len(failures)} failed")
raise SystemExit(bool(failures))
