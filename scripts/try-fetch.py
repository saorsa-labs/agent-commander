#!/usr/bin/env python3
"""Tries the downloader against a server on this machine that breaks off, stalls, lies and goes away.

    blood build apps/fetch_model -o build/fetch_model
    scripts/try-fetch.py build/fetch_model [MODEL.gguf] [--silent]

Without a model a made-up file of 200 MB is used. It needs openssl for a signature with a throwaway key. Nothing leaves
this machine, and everything is written to a temporary folder that is removed at the end.
"""
import hashlib, http.server, json, os, re, shutil, subprocess, sys, tempfile, threading, time

TOOL = os.path.abspath(sys.argv[1])
PIECE = 64 * 1024 * 1024
tmp = tempfile.mkdtemp(prefix="try-fetch-")
given = [a for a in sys.argv[2:] if not a.startswith("--")]
model = given[0] if given else os.path.join(tmp, "made-up.gguf")
if not given:
    with open(model, "wb") as f:
        for _ in range(200): f.write(os.urandom(1024 * 1024))
size = os.path.getsize(model)
how, asked = {}, []          # how each mirror behaves, and what it was asked for


class Server(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a): pass

    def do_GET(self):
        path = self.path.strip("/")
        if path in ("list.json", "list.json.sig"):
            body = open(os.path.join(tmp, path), "rb").read()
            self.send_response(200); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body); return
        mirror, piece = path.split("/"); n = int(piece); at = n * PIECE; want = min(PIECE, size - at)
        rng = re.match(r"bytes=(\d+)-$", self.headers.get("Range") or ""); skip = int(rng[1]) if rng else 0
        mood = how.get(mirror, "good"); times = sum(1 for a in asked if a[:2] == (mirror, n)); asked.append((mirror, n, skip))
        if mood == "gone": self.send_response(404); self.send_header("Content-Length", "0"); self.end_headers(); return
        if mood == "busy" and times == 0: self.send_response(503); self.send_header("Content-Length", "0"); self.end_headers(); return
        if mood == "deaf": skip = 0
        self.send_response(206 if skip else 200)
        if skip: self.send_header("Content-Range", f"bytes {skip}-{want - 1}/{want}")
        self.send_header("Content-Length", str(want - skip)); self.end_headers()
        stop = want
        if mood in ("breaks", "deaf", "silent") and times == 0: stop = skip + (want - skip) // 3
        with open(model, "rb") as f:
            f.seek(at + skip); left = stop - skip
            while left > 0:
                b = f.read(min(1 << 20, left)); left -= len(b)
                if mood == "lies": b = b[:-1] + bytes([b[-1] ^ 1])
                try: self.wfile.write(b)
                except OSError: return
                if mood == "slow": time.sleep(0.05)
        if mood == "silent" and times == 0: time.sleep(45); self.close_connection = True; return
        if stop < want: self.close_connection = True; self.connection.shutdown(2)


class Quiet(http.server.ThreadingHTTPServer):
    def handle_error(self, *a): pass         # a client that was killed on purpose


def publish(port, mirrors, version="1", sequence=1, spoil=False):
    pieces, whole = [], hashlib.sha256()
    with open(model, "rb") as f:
        while b := f.read(PIECE): whole.update(b); pieces.append({"size": len(b), "sha256": hashlib.sha256(b).hexdigest()})
    m = {"id": "fae-small", "version": version, "file": "model.gguf", "size": size, "sha256": whole.hexdigest(), "license": "Apache-2.0", "min_memory_gb": 1, "pieces": pieces, "mirrors": [f"http://127.0.0.1:{port}/{x}/" for x in mirrors]}
    path = os.path.join(tmp, "list.json")
    json.dump({"format": "mootstone-models/1", "sequence": sequence, "expires": "2100-01-01T00:00:00Z", "models": [m]}, open(path, "w"))
    subprocess.run(["openssl", "pkeyutl", "-sign", "-rawin", "-inkey", tmp + "/key.pem", "-in", path, "-out", tmp + "/sig"], check=True)
    open(path + ".sig", "w").write(open(tmp + "/sig", "rb").read().hex() + "\n")
    if spoil: open(path, "a").write(" ")


def start(port, key, to): return subprocess.Popen([TOOL, "--trial", "--list", f"http://127.0.0.1:{port}/list.json", "--key", "trial:" + key, "--to", to], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, text=True)


def same(to):
    p = os.path.join(to, "fae-small@1", "model.gguf")
    if not os.path.exists(p): return False
    return subprocess.run(["cmp", "-s", p, model]).returncode == 0


failed = 0


def check(what, good, more=""):
    global failed
    failed += not good
    print(("ok    " if good else "WRONG ") + what + (f"  ({more})" if more else ""), flush=True)


try:
    subprocess.run(["openssl", "genpkey", "-algorithm", "ed25519", "-out", tmp + "/key.pem"], check=True, capture_output=True)
    key = subprocess.run(["openssl", "pkey", "-in", tmp + "/key.pem", "-pubout", "-outform", "DER"], check=True, capture_output=True).stdout[-32:].hex()
    server = Quiet(("127.0.0.1", 0), Server); port = server.server_address[1]
    threading.Thread(target=server.serve_forever, daemon=True).start()
    publish(port, ["a", "b"])
    moods = (("good", "a good server"), ("breaks", "a server that breaks off each piece once"), ("deaf", "one that breaks off and cannot go on in the middle"), ("busy", "one that is busy at first"), ("lies", "one that changes a byte"), ("gone", "one that is gone"))
    # Each piece costs half a minute of silence, so it is only tried when asked for.
    if "--silent" in sys.argv: moods = (("silent", "one that goes silent and does not hang up"),); PIECE = min(size, 256 * 1024 * 1024); publish(port, ["a", "b"])
    for mood, words in moods:
        how.clear(); how["a"] = mood; asked.clear(); to = os.path.join(tmp, "home"); shutil.rmtree(to, ignore_errors=True); t = time.time()
        p = start(port, key, to); p.communicate(timeout=120); t = time.time() - t
        check(words, p.returncode == 0 and same(to), f"{t:.1f} s, asked a {sum(a[0] == 'a' for a in asked)} and b {sum(a[0] == 'b' for a in asked)} times, {sum(a[2] > 0 for a in asked)} in the middle")
    if "--silent" in sys.argv: raise SystemExit(1 if failed else 0)
    # Killed in the middle, and started again.
    how.clear(); how["a"] = "slow"; asked.clear(); shutil.rmtree(to); p = start(port, key, to); part = os.path.join(to, "fae-small@1.part")
    for _ in range(600):
        if os.path.exists(part) and os.path.getsize(part) > PIECE * 1.4: break
        time.sleep(0.02)
    second = start(port, key, to); out = second.communicate(timeout=20)[0]; check("a second one at the same time keeps away", "Another MootStone" in out)
    p.kill(); p.wait(); had = os.path.getsize(part); how.clear(); asked.clear()
    p = start(port, key, to); p.communicate(timeout=120)
    check("killed in the middle, it goes on from there", p.returncode == 0 and same(to) and asked[0][1] == 1 and asked[0][2] > 0, f"{had // 1_000_000} MB were kept")
    p = start(port, key, to); out = p.communicate(timeout=60)[0]; check("it is not fetched twice", "in use already" in out)
    shutil.rmtree(to); publish(port, ["a"], spoil=True); p = start(port, key, to); out = p.communicate(timeout=60)[0]; check("a list that was changed after signing is refused", p.returncode == 1 and "not signed" in out)
finally:
    shutil.rmtree(tmp, ignore_errors=True)
sys.exit(1 if failed else 0)
