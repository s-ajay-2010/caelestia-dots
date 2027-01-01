"""Checks the browser extension in a Brave of its own, without a window: a new profile, and a stand-in for the review
sites, so neither your tabs nor your sign-ins are touched. The counts must match those of .local/bin/ysws-reviews.
  python -I tools/test-browser.py [path of brave.exe]
With --real it only asks the real sites, which must all say that nobody is signed in."""
import http.server, importlib.machinery, importlib.util, json, os, pathlib, shutil, ssl, subprocess, sys, tempfile, threading, time, urllib.parse, urllib.request, winreg

root = pathlib.Path(__file__).resolve().parent.parent
real = "--real" in sys.argv
brave = next((a for a in sys.argv[1:] if a != "--real"), None) or r"C:\Program Files\BraveSoftware\Brave-Browser-Beta\Application\brave.exe"
temp = pathlib.Path(tempfile.mkdtemp(prefix="caelestia-browser-"))
user = "caelestia-browser-test"

PAGES = {
    "ari.example/programs": '<p><a class="name x" href="./p/disposition">Dispo &amp; more</a> <b>5</b> waiting to review</p>'
                                 '<p><a class="name" href="/p/3am">3am</a> all done</p><script>"9 waiting to review"</script>',
    "uri.example/programs": '<div class="text-[17.5px] b">Coral</div><div class="text-[15px] font-bold">Software</div><i>·</i> 47 waiting to review'
                                 '<div class="text-[15px] font-bold">Hardware</div> 2 waiting to review<div class="text-[17.5px]">Empty</div>',
    "thesis.example/": '<meta http-equiv="x" content="1;url=/p/embassy">',
    "thesis.example/p/embassy/t1": "<title>T1 · Thesis</title><p>Thesis | Thesis | Embassy | x</p><a>T1 Verify</a> <a>T2 Justify <b>15</b></a> <a>T3 Unified <b>18</b></a> <h1>T1 Verify</h1>",
    "contd.example/review": "<p>3<!-- --> waiting on builders</p>",
    "contd.example/review/ships": "<a>1st pass <b>5</b></a>",
    "contd.example/review/pool": "<a>Pending <b>1</b></a>",
    "shipmas.example/admin/reviews": "<nav>Copy tracker post <b>2</b> waiting</nav> <p>6 approved, to grant</p>",
    "opal.example/api/events": json.dumps({"events": [{"slug": "coral", "name": "Coral", "isMember": True}, {"slug": "mine", "name": "Mine", "isMember": True},
                                                           {"slug": "other", "name": "Other", "isMember": False}]}),
    "opal.example/api/events/coral": json.dumps({"permissions": ["projects.review"], "fraudOpen": 4, "projectCounts": {"pending": 7, "pending_hq": 2}}),
    "opal.example/api/events/mine": json.dumps({"permissions": ["projects.view"], "fraudOpen": 0, "projectCounts": {"pending": 9}}),
}
QUEUE = [{"isUpdate": False}, {"isUpdate": True, "claimedBy": "x"}, {"isUpdate": True}]


class Sites(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def do_GET(self):
        host, path = self.headers["Host"].split(":")[0], self.path.partition("?")[0]
        status, headers, body = 200, {"Content-Type": "text/html; charset=utf-8"}, "<title>Page</title>"
        cookies = self.headers.get("Cookie", "")
        if host == "api.terra.example":
            ok = self.headers.get("Authorization") == "Bearer token"
            status, body = (200, json.dumps({"items": QUEUE})) if ok else (401, "{}")
        elif path == "/signin":
            headers["Set-Cookie"] = "session=1; Secure; HttpOnly; Path=/; SameSite=" + ("Strict" if host.startswith("uri") else "Lax")
            body = "<title>In</title><script>setTimeout(() => localStorage.terra_auth_token = 'token', 500)</script>"  # After terra.js has looked
        elif host + path in PAGES:
            if "session=1" in cookies:
                body = PAGES[host + path]
            else:
                status, headers["Location"] = 302, "/login"
        self.send_response(status)
        for item in headers.items():
            self.send_header(*item)
        self.end_headers()
        self.wfile.write(body.encode())


def check(name, ok, detail=""):
    print("ok  " if ok else "FAIL", name, "" if ok else detail)
    failures.append(name) if not ok else None


def ask(**request):
    with open(rf"\\.\pipe\caelestia-browser-{user}", "r+b", buffering=0) as pipe:
        pipe.write(json.dumps(request).encode() + b"\n")
        data = b""
        while not data.endswith(b"\n"):
            data += pipe.read(65536)
    return json.loads(data)


def until(test, seconds=20):
    end = time.time() + seconds
    while time.time() < end:
        try:
            if value := test():
                return value
        except OSError:
            pass
        time.sleep(.2)


def devtools(path, method="GET"):
    with urllib.request.urlopen(urllib.request.Request(f"http://127.0.0.1:{port}/json/{path}", method=method)) as answer:
        return json.load(answer)


def tabs():
    return [t["url"] for t in devtools("list") if t["type"] == "page"]


subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=test",
                "-keyout", str(temp / "key"), "-out", str(temp / "cert")], check=True, capture_output=True, env=os.environ | {"MSYS2_ARG_CONV_EXCL": "*"})
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
context.load_cert_chain(temp / "cert", temp / "key")
http.server.ThreadingHTTPServer.request_queue_size = 64
server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Sites)
server.socket = context.wrap_socket(server.socket, server_side=True)
threading.Thread(target=server.serve_forever, daemon=True).start()

env = {k: v for k, v in os.environ.items() if not k.startswith("XDG_")} | {"CAELESTIA_HOME": (temp / "home").as_posix(), "USERNAME": user}
cli = str(root / "build/bin/caelestia.exe")
# Registering replaces the entry of the installed shell, so that comes back at the end
KEYS = [rf"Software\{name}\NativeMessagingHosts\caelestia.dashboard" for name in (r"Google\Chrome", "Chromium")]


def registered(key):
    try:
        return winreg.QueryValue(winreg.HKEY_CURRENT_USER, key)
    except FileNotFoundError:
        return None


before_test = {key: registered(key) for key in KEYS}
print("Registered before:", before_test)
subprocess.run([cli, "browser", "register"], env=env, check=True)
browser = subprocess.Popen([brave, "--headless=new", f"--user-data-dir={temp / 'profile'}", "--no-first-run", "--remote-debugging-port=0",
                            f"--load-extension={root / 'extension'}", "about:blank"] +
                           ([] if real else ["--ignore-certificate-errors", f"--host-resolver-rules=MAP *.example 127.0.0.1:{server.server_port}, MAP hackatime.hackclub.com 127.0.0.1:{server.server_port}"]),
                           env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
failures = []
try:
    port = int(until(lambda: (temp / "profile/DevToolsActivePort").read_text()).split()[0])
    answer = until(lambda: ask(type="reviews"))
    check("the extension connects", answer, "no answer. Targets: " + str([(t["type"], t["url"]) for t in devtools("list")]))
    if answer:
        check("signed out everywhere", [s.get("error") for s in answer["sites"]] == ["not signed in"] * 7, answer)
    if answer and not real:
        for site in ("ari", "uri", "thesis", "contd", "shipmas", "opal", "terra"):
            devtools("new?" + urllib.parse.quote(f"https://{site}.example/signin"), "PUT")
        time.sleep(2)
        got = {s["site"]: s.get("rows", s.get("error")) for s in ask(type="reviews")["sites"]}

        loader = importlib.machinery.SourceFileLoader("ysws", str(root.parent / ".local/bin/ysws-reviews"))
        linux = importlib.util.module_from_spec(importlib.util.spec_from_loader("ysws", loader))
        sys.dont_write_bytecode = True
        loader.exec_module(linux)
        linux.get = lambda url: PAGES[url.removeprefix("https://")]
        for site, read in (("Ari", linux.ari), ("URI", linux.uri), ("Thesis", linux.thesis), ("cont.d", linux.contd), ("Shipmas", linux.shipmas), ("Opal", linux.opal)):
            check(f"{site} as on Linux", got[site] == read(), f"\n  {got[site]}\n  {read()}")
        check("Terra", got["Terra"] != "not signed in" and [(s["name"], s["count"]) for s in got["Terra"][0]["stages"]] ==
              [("New ships", 1), ("Updates", 2), ("Claimed", 1)] and got["Terra"][0]["pending"] == 3, got["Terra"])
        for tab in devtools("list"):
            if tab["url"].startswith("https://terra."):
                urllib.request.urlopen(f"http://127.0.0.1:{port}/json/close/{tab['id']}").close()
        time.sleep(.5)
        check("Terra without its tab", "rows" in ask(type="reviews", site="Terra")["sites"][0])
        check("only one site", [s["site"] for s in ask(type="reviews", site="URI")["sites"]] == ["URI"])

        before = len(tabs())
        ask(type="open", url="https://hackatime.hackclub.com/my/projects/Flight%20monitor")
        time.sleep(.5)
        check("opens a new tab", len(tabs()) == before + 1, tabs())
        title = ask(type="open", url="https://hackatime.hackclub.com/my/projects/Flight%20monitor").get("title")
        check("finds it again", len(tabs()) == before + 1 and title == "Page", (title, tabs()))
        ask(type="open", url="https://hackatime.hackclub.com/my")
        check("finds a page below", len(tabs()) == before + 1, tabs())
        ask(type="open", url="https://hackatime.hackclub.com/my/projects/Flight")
        time.sleep(.5)
        check("not a longer name", len(tabs()) == before + 2, tabs())
        check("only web pages", "error" in ask(type="open", url="file:///C:/Windows/win.ini"))
        check("knows the browser", ask(type="open", url="https://ari.example/").get("browser") == browser.pid, browser.pid)

        subprocess.run([cli, "reviews"], env=env, capture_output=True, timeout=60)
        cache = temp / "home/.cache/ysws-reviews.json"
        rows = json.loads(cache.read_text("utf-8"))
        check("writes the counts", sum(r["pending"] for r in rows) == 5 + 49 + 33 + 6 + 3 + 2 and all(r["time"] for r in rows), rows)
        PAGES["ari.example/programs"] = "<p>redesigned</p>"
        subprocess.run([cli, "reviews", "site", "Ari"], env=env, capture_output=True, timeout=60)
        rows = json.loads(cache.read_text("utf-8"))
        ari = [r for r in rows if r["site"] == "Ari"]
        check("keeps old counts on errors", len(ari) == 2 and all(r["stale"] and r["error"] for r in ari) and len(rows) == 8, rows)
        subprocess.run([cli, "browser", "stop"], env=env, timeout=10)
        subprocess.run([cli, "reviews"], env=env, capture_output=True, timeout=60)
        rows = json.loads(cache.read_text("utf-8"))
        check("keeps the counts without a browser", len(rows) == 8 and all(r["offline"] for r in rows), rows)
finally:
    browser.terminate()
    browser.wait(10)
    server.shutdown()
    for key, value in before_test.items():
        if value and pathlib.Path(value).exists():
            winreg.SetValue(winreg.HKEY_CURRENT_USER, key, winreg.REG_SZ, value)
        else:
            winreg.DeleteKey(winreg.HKEY_CURRENT_USER, key)
    for _ in range(10):
        shutil.rmtree(temp, ignore_errors=True)
        if not temp.exists():
            break
        time.sleep(.3)
print(f"{len(failures)} failed")
raise SystemExit(bool(failures))
