#!/usr/bin/env python3
"""Has a model on this computer write a look, builds it behind the fence and looks it over: all of it, for real.

    python3 scripts/try-look.py                              with a pretend model, as CI does on Linux
    python3 scripts/try-look.py --door http://127.0.0.1:8080 --model NAME [--wish "Winter"]...

It works with the last commit, in a passing folder, and touches nothing else of yours.
"""
import argparse, http.server, json, os, pathlib, re, shutil, subprocess, sys, tempfile, threading

ROOT = pathlib.Path(__file__).resolve().parent.parent
VERSION = re.search(r'toolchain: "([^"]+)"', (ROOT / "workspace.blood").read_text())[1]
TEST = "mootstone.bench.a look from a model on this computer comes true"
LINE = re.search(r"^const BANDS: .*$", (ROOT / "apps/mootstone/folk.blood").read_text(), re.M)[0]


class Pretend(http.server.BaseHTTPRequestHandler):
    """Its first answer does not fit, so that it has to be told so, and the second one does."""
    asked = []

    def do_POST(self):
        q = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        self.asked.append(q)
        other = LINE.replace("0xC98F7A", "0x2F6B4F")
        edits = ("no such line", other) if len(q["messages"]) == 1 else (LINE, other)
        text = "x" if q["max_tokens"] == 1 else "NAME: Greener coats\n\n<<<<\n%s\n====\n%s\n>>>>" % edits
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.end_headers()
        for i in range(0, len(text), 9):
            self.wfile.write(b"data: " + json.dumps({"choices": [{"delta": {"content": text[i:i + 9]}}]}).encode() + b"\n\n")
        end = {"choices": [{"delta": {}, "finish_reason": "length" if text == "x" else "stop"}]}
        self.wfile.write(b"data: " + json.dumps(end).encode() + b"\n\ndata: [DONE]\n\n")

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
    home = pathlib.Path(o.keep or tempfile.mkdtemp(prefix="try-look-")).resolve()
    try:
        # A home of its own, with the compiler where a computer of somebody has it.
        # Many have a link there, which has to work behind the fence too.
        if not (home / ".blood").exists():
            (home / "elsewhere").mkdir(parents=True)
            (home / ".blood").symlink_to(home / "elsewhere")
        tools = home / ".blood/toolchains" / f"v{VERSION}"
        pkgs = home / ".cache/blood/v1/pkgs"
        if not tools.exists():
            mine = pathlib.Path.home() / f".blood/toolchains/v{VERSION}"
            shutil.copytree(mine if mine.exists() else pathlib.Path(blood).resolve().parent, tools, symlinks=True)
            shutil.copytree(pathlib.Path.home() / ".cache/blood/v1/pkgs", pkgs, symlinks=True)
        (home / "own").mkdir(mode=0o700, exist_ok=True)
        shutil.rmtree(home / "code", ignore_errors=True)
        subprocess.run(["git", "clone", "-q", ROOT.as_uri(), str(home / "code")], check=True)
        subprocess.run(["git", "-C", str(home / "code"), "checkout", "-q", "-B", "try-look"], check=True)
        env = dict(os.environ, MOOTSTONE_TRY_HOME=str(home), MOOTSTONE_TRY_DOOR=o.door, MOOTSTONE_TRY_MODEL=o.model,
                   MOOTSTONE_TRY_URL=(home / "code").as_uri(), MOOTSTONE_TRY_AT="try-look",
                   MOOTSTONE_TRY_WISHES="|".join(o.wish or ["Greener coats"]))
        got = subprocess.run([blood, "test", "apps/mootstone", "-k", "comes true", f"--timeout={TEST}=1500"], cwd=ROOT, env=env, stdin=subprocess.DEVNULL).returncode
        told = home / "told"
        print(told.read_text() if told.exists() else "It did not come to an end.")
        if server and got:
            for q in Pretend.asked[2:]:
                print("It was told:", q["messages"][-1]["content"][:600])
        if server and got == 0:
            # It was told once that its answer did not fit, and read ahead what the wish began with, unless this
            # computer runs on its battery.
            *ahead, first, second = (q["messages"] for q in Pretend.asked)
            assert all(first[0]["content"].startswith(x[0]["content"]) for x in ahead) and len(second) == 3, "it was not asked as it should be"
            print(f"The pretend model read ahead {len(ahead)} time, was asked twice, and its look came true.")
        return got if told.exists() else 1
    finally:
        if not o.keep:
            shutil.rmtree(home, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
