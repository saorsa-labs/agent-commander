#!/usr/bin/env python3
"""Has a model on this computer make a small app and then change it, through all of the app's own code: for real, but
without a window.

    python3 scripts/try-app.py                               with a pretend model, which gets it wrong once
    python3 scripts/try-app.py --door http://127.0.0.1:8080 --model NAME --wish "A tally of boats" [--wish "And birds"]

It works in a passing folder, and touches nothing else of yours. Only on macOS, where such a fence was tried.
"""
import argparse, http.server, json, os, pathlib, re, shutil, subprocess, sys, tempfile, threading

ROOT = pathlib.Path(__file__).resolve().parent.parent
VERSION = re.search(r'toolchain: "([^"]+)"', (ROOT / "workspace.blood").read_text())[1]
TEST = "mootstone.smith.a model on this computer makes an app and changes it"
START = re.search(r'^pub const START: str = r#"(.*?)"#$', (ROOT / "apps/mootstone/kit.blood").read_text(), re.M | re.S)[1]


class Pretend(http.server.BaseHTTPRequestHandler):
    """It writes what does not even compile and says that it is done, and is told so. Later it changes a word."""
    asked = []
    ways = []

    def reply(self, kind, body):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/v1/models":
            self.reply("application/json", json.dumps({"data": [{"id": "pretend", "max_model_len": 65536}]}).encode())
        else:
            self.send_error(404)

    def do_DELETE(self):
        self.ways.append("closed " + self.path)
        self.reply("application/json", b"{}")

    def do_POST(self):
        q = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        if self.path == "/forwards":
            # As x0x would, but the way leads back here.
            self.ways.append("opened")
            self.reply("application/json", json.dumps({"local_addr": "127.0.0.1:%d" % self.server.server_port}).encode())
            return
        self.asked.append(q)
        # What hands looked at for it, before it was asked, is not its own.
        said = [m for m in q["messages"] if m["role"] == "assistant" and all(c["id"].startswith("c") for c in m.get("tool_calls") or [])]
        again = "And birds" in json.dumps(q["messages"])
        write = lambda text: ("write", {"path": "my_app.blood", "content": text})
        look = ("bash", {"command": "cat my_app.blood; ls ~ /Users; curl -sm 2 http://127.0.0.1:%d/v1/models; echo end" % self.server.server_port})
        steps = [look, write(START + "\n// And birds.\n"), None] if again else [look, write("namespace my_app\nfn odd("), None, write(START), None]
        do = steps[min(len(said), len(steps) - 1)]
        d = {"role": "assistant", "content": "" if do else "Your tally is ready."}
        if do:
            d["tool_calls"] = [{"index": 0, "id": f"c{len(said)}", "type": "function", "function": {"name": do[0], "arguments": json.dumps(do[1])}}]
        parts = [{"index": 0, "delta": d, "finish_reason": None}, {"index": 0, "delta": {}, "finish_reason": "tool_calls" if do else "stop"}]
        self.reply("text/event-stream", ("".join("data: %s\n\n" % json.dumps({"choices": [p]}) for p in parts) + "data: [DONE]\n\n").encode())

    def log_message(self, *a):
        pass


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--door", default="")
    p.add_argument("--model", default="pretend")
    p.add_argument("--wish", action="append", default=[])
    p.add_argument("--keep", default="", help="put everything here, and leave it there")
    o = p.parse_args()
    blood = os.environ.get("BLOOD") or shutil.which("blood") or sys.exit("There is no blood here.")
    server = None
    if not o.door:
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Pretend)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        o.door = f"http://127.0.0.1:{server.server_port}"
    home = pathlib.Path(o.keep or tempfile.mkdtemp(prefix="try-app-")).resolve()
    try:
        tools = home / ".blood/toolchains" / f"v{VERSION}"
        if not tools.exists():
            mine = pathlib.Path.home() / f".blood/toolchains/v{VERSION}"
            shutil.copytree(mine if mine.exists() else pathlib.Path(blood).resolve().parent, tools, symlinks=True)
        (home / "own").mkdir(mode=0o700, exist_ok=True)
        if server:
            (home / "x0x").mkdir(exist_ok=True)
            (home / "x0x/api.port").write_text(f"127.0.0.1:{server.server_port}")
            (home / "x0x/api-token").write_text("pretend")
        before = set(pathlib.Path("/tmp").glob("mootstone-*"))
        env = dict(os.environ, MOOTSTONE_TRY_HOME=str(home), MOOTSTONE_TRY_DOOR=o.door, MOOTSTONE_TRY_MODEL=o.model,
                   MOOTSTONE_TRY_WISHES="|".join(o.wish or ["A tally of boats", "And birds"]))
        got = subprocess.run([blood, "test", "apps/mootstone", "-k", "makes an app and changes it", f"--timeout={TEST}=7500"], cwd=ROOT, env=env, stdin=subprocess.DEVNULL).returncode
        told = home / "told"
        print(told.read_text() if told.exists() else "It did not come to an end.")
        if server and got:
            for q in Pretend.asked:
                print("It was told:", str(q["messages"][-1]["content"])[:1500], "\n")
        if server and got == 0:
            results = [m["content"] for q in Pretend.asked for m in q["messages"] if m["role"] == "tool"]
            looks = [r for r in results if "end" in r and "namespace my_app" in r]
            if looks:
                print("What it saw of the rest:", looks[0].split("}")[-1].strip())
            assert looks and all(pathlib.Path.home().name not in r and '"data"' not in r for r in looks), "it saw what lies outside"
            left = set(pathlib.Path("/tmp").glob("mootstone-*")) - before
            print("Closed in the middle:", Pretend.ways, "and left in /tmp:", len(left))
            assert Pretend.ways == ["opened", f"closed /forwards/127.0.0.1:{server.server_port}"] and not left, "something was left behind"
            print(f"The pretend model was asked {len(Pretend.asked)} times, and its app was made and changed.")
        return got if told.exists() else 1
    finally:
        if not o.keep:
            shutil.rmtree(home, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
