"""Drives a preview shell (tools/run-test.sh). Each argument is one step:
  wait:<seconds>   shot:<name>   ipc:<target> <function> <args...>   anything else is QML code
In code, test.move/press/release/click(x, y), test.wheel(x, y, steps), test.type(text),
test.key(Qt.Key_Down) and test.windows() reach the shell's windows, not the real pointer."""
import json, os, pathlib, subprocess, sys, time

root = pathlib.Path(__file__).resolve().parent.parent


def ask(pipe, line):
    for _ in range(100):
        try:
            with open(rf"\\.\pipe\{pipe}-{os.environ['USERNAME']}", "r+b", buffering=0) as f:
                f.write(line.encode() + b"\n")
                data = b""
                while not data.endswith(b"\n"):
                    data += f.read(65536)
                return json.loads(data)["text"]
        except FileNotFoundError:
            time.sleep(.2)
        except OSError:
            time.sleep(.05)
    sys.exit(f"The shell does not answer on {pipe}")


for step in sys.argv[1:]:
    kind, _, rest = step.partition(":")
    if kind == "wait":
        time.sleep(float(rest))
    elif kind == "shot":
        path = root / "build/shots" / f"{rest}.png"
        path.parent.mkdir(exist_ok=True)
        subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(root / "tools/screenshot.ps1"),
                        "-Path", str(path)], stdout=subprocess.DEVNULL)
    elif kind == "ipc":
        target, function, *args = rest.split(" ")
        print(ask("caelestia-ipc", json.dumps({"target": target, "function": function, "args": args})))
    else:
        code = " ".join(step.splitlines())
        print(ask("caelestia-test", code))
