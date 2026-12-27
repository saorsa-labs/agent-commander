#!/usr/bin/env python3
"""Tries publish-model.py from beginning to end, against a stand-in for the store on this machine.

    blood build apps/fetch_model -o build/fetch_model
    scripts/try-publish.py build/fetch_model [MODEL.gguf]

Without a model a made-up file of 150 MB is used. It needs OpenSSL 3. Keys and secrets are made up, nothing leaves this
machine, and everything is written to a temporary folder that is removed at the end.
"""
import hashlib, http.server, importlib.util, json, os, shutil, subprocess, sys, tempfile, threading

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("publish", HERE + "/publish-model.py")
publish = importlib.util.module_from_spec(spec); spec.loader.exec_module(publish)
TOOL = os.path.abspath(sys.argv[1])
tmp = tempfile.mkdtemp(prefix="try-publish-")
KEY, SECRET, BUCKET = "made-up-id", "made-up-secret", "models"
store, headers_of, puts, moods = {}, {}, [], {}


class Store(http.server.BaseHTTPRequestHandler):
    """PUT is R2, and takes only what is signed. GET is the public address in front of it, and Hugging Face."""
    protocol_version = "HTTP/1.1"

    def log_message(self, *a): pass

    def answer(self, code, body=b""):
        self.send_response(code); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)

    def do_PUT(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        name = self.path.removeprefix(f"/{BUCKET}/"); puts.append(name)
        sha = hashlib.sha256(body).hexdigest()
        names = self.headers["Authorization"].split("SignedHeaders=")[1].split(",")[0].split(";")
        own = {k: self.headers[k] for k in names if k not in ("host", "x-amz-date", "x-amz-content-sha256")}
        right = publish.authorization("PUT", self.headers["Host"], self.path, own, sha, KEY, SECRET, self.headers["x-amz-date"])
        if self.headers["Authorization"] != right or self.headers["x-amz-content-sha256"] != sha: return self.answer(403)
        if moods.pop(name, None) == "busy": return self.answer(503)
        if self.headers["If-None-Match"] == "*" and name in store: return self.answer(412)
        store[name] = body; headers_of[name] = self.headers["Cache-Control"]
        self.answer(200)

    def do_GET(self):
        name = self.path.split("?")[0].strip("/")
        if name.startswith("hf/"): name = name.removeprefix("hf/")
        self.answer(200, store[name]) if name in store else self.answer(404)


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Store)
threading.Thread(target=server.serve_forever, daemon=True).start()
HOST = f"http://127.0.0.1:{server.server_port}"
ENV = {"PATH": os.environ["PATH"], "HOME": tmp, "R2_ENDPOINT": HOST, "R2_BUCKET": BUCKET, "R2_ACCESS_KEY_ID": KEY, "R2_SECRET_ACCESS_KEY": SECRET}
failed = []


def run(*a, **env):
    r = subprocess.run([sys.executable, HERE + "/publish-model.py", *a], env=ENV | env, cwd=tmp, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if SECRET in r.stdout: failed.append("a secret was printed")
    return r.returncode, r.stdout


def expect(what, got, code, text=""):
    ok = got[0] == code and text in got[1]
    print(("ok    " if ok else "WRONG ") + what, flush=True)
    if not ok: failed.append(what); print(got[1][-1500:])


def that(what, ok): expect(what, (0 if ok else 1, ""), 0)


try:
    # Amazon's own example of a signed PUT, from its documentation of version 4 of its signatures.
    example = publish.authorization("PUT", "examplebucket.s3.amazonaws.com", "/test%24file.text", {"Date": "Fri, 24 May 2013 00:00:00 GMT", "x-amz-storage-class": "REDUCED_REDUNDANCY"}, "44ce7dd67c959e0d3524ffac1771dfbba87d2b6b4b4e99e42034a8b803f8b072", "AKIAIOSFODNN7EXAMPLE", "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY", "20130524T000000Z", "us-east-1")
    that("a request is signed as Amazon says", example.endswith("98ad721746da40c64f1a55b78f14c238d841ea1380cd77a1b5971af0ece108bd"))

    model = os.path.abspath(sys.argv[2]) if len(sys.argv) > 2 else tmp + "/made-up.gguf"
    if len(sys.argv) < 3:
        with open(model, "wb") as f: f.write(b"GGUF"); f.write(os.urandom(150 * 1024 * 1024))
    h = hashlib.sha256()
    for b in publish.pieces_of(model): h.update(b)
    sha = h.hexdigest()
    about = ["--id", "fae-small", "--license", "Apache-2.0", "--memory", "8"]
    expect("another model than the one named is refused", run("cut", model, "--sha256", "0" * 64, "--version", "1", *about, "--to", "wrong"), 1, "is not the model you named")
    expect("and cannot be sent", run("send", "wrong", "--public", HOST), 1)
    expect("a name with a path in it is refused", run("cut", model, "--sha256", sha, "--version", "../1", *about, "--to", "bad"), 1, "cannot be a name")
    expect("a model is cut", run("cut", model, "--sha256", sha, "--version", "1", *about, "--to", "out"), 0)
    folder = f"fae-small/1/{sha[:16]}"

    expect("a wrong key is refused at once", run("send", "out", "--public", HOST, R2_SECRET_ACCESS_KEY="another"), 1, "was refused: 403")
    moods[f"{folder}/0001"] = "busy"
    expect("it is sent, though the store is busy once", run("send", "out", "--public", HOST), 0, "Again in 2 s")
    that("with a long time to keep it", headers_of[f"{folder}/0000"] == publish.FOREVER)
    before = dict(store)
    expect("sending again changes nothing", run("send", "out", "--public", HOST), 0, "was there already")
    that("really nothing", store == before)
    expect("both files hold every address once", run("check", "out/model.json", "out/model.json", "--tool", TOOL, "--trial", "--to", "model.json"), 0, "in use: fae-small@1")
    m = json.load(open(tmp + "/model.json"))
    that("and what comes out names one address", m["mirrors"] == [f"{HOST}/{folder}/"])
    expect("an address without https is refused outside a trial", run("check", "model.json", "--tool", TOOL), 1, "has to begin with https://")

    # A second copy, which has gone bad where the first is good.
    json.dump(m | {"mirrors": [f"{HOST}/hf/{folder}-bad/"]}, open(tmp + "/bad.json", "w"))
    for n in range(len(m["pieces"])): store[f"{folder}-bad/{n:04}"] = store[f"{folder}/{n:04}"]
    store[f"{folder}-bad/0001"] = b"x" + store[f"{folder}/0001"][1:]
    expect("a copy that is wrong is found behind a good one", run("check", "model.json", "bad.json", "--tool", TOOL, "--trial"), 1, "could not be fetched")

    for k in ("main", "spare", "other"): subprocess.run(["openssl", "genpkey", "-algorithm", "ed25519", "-out", f"{tmp}/{k}.pem"], check=True)
    with open(tmp + "/keys", "w") as f: f.write("# two keys\n" + "".join(f"{k}:{run('public', k + '.pem')[1].strip()}\n" for k in ("main", "spare")))
    expect("it is signed", run("sign", "model.json", "--key", "spare.pem", "--keys", "keys", "--to", "list", "--trial"), 0, sha)
    expect("the list is checked as the app does", run("list", "list", "--keys", "keys", "--tool", TOOL, "--trial"), 0, "in use: fae-small@1")
    expect("and published", run("list", "list", "--keys", "keys", "--public", HOST, "--trial"), 0, "is published")
    that("with no time to keep it", headers_of["models.json"] == headers_of["models.json.sig"] == "no-store")
    expect("again, for one that was broken off", run("list", "list", "--keys", "keys", "--public", HOST, "--trial"), 0, "is published")

    shutil.copytree(tmp + "/list", tmp + "/old")
    expect("a list gets a new end without a model", run("sign", "--key", "main.pem", "--keys", "keys", "--to", "list", "--trial"), 0, sha)
    old, new = (json.load(open(f"{tmp}/{x}/models.json")) for x in ("old", "list"))
    that("a higher number, and the same models", new["sequence"] > old["sequence"] and new["models"] == old["models"])
    json.dump(m | {"id": "fae-large"}, open(tmp + "/large.json", "w"))
    expect("a second model joins the first", run("sign", "large.json", "--key", "main.pem", "--keys", "keys", "--to", "list", "--trial"), 0)
    that("and both are in the list", [x["id"] for x in json.load(open(tmp + "/list/models.json"))["models"]] == ["fae-small", "fae-large"])
    expect("it is published too", run("list", "list", "--keys", "keys", "--public", HOST, "--trial"), 0, "is published")
    expect("the old list does not come back", run("list", "old", "--keys", "keys", "--public", HOST, "--trial"), 1, "is newer")
    shutil.copytree(tmp + "/list", tmp + "/strange")
    expect("a list with a strange key", run("sign", "--key", "other.pem", "--keys", "keys", "--to", "strange", "--trial"), 0)
    expect("is refused", run("list", "strange", "--keys", "keys", "--public", HOST, "--trial"), 1, "is not signed with a key")
    with open(tmp + "/list/models.json", "a") as f: f.write(" ")
    expect("so is one that was changed after it was signed", run("list", "list", "--keys", "keys", "--public", HOST, "--trial"), 1, "is not signed with a key")
    expect("nor is that signed again", run("sign", "--key", "main.pem", "--keys", "keys", "--to", "list", "--trial"), 1, "is not signed with a key")
    expect("no address is not the same as none asked for", run("list", "old", "--keys", "keys", "--public", ""), 1)
    expect("also when a model is sent", run("send", "out", "--public", ""), 1, "has to begin with https://")

    key = open(tmp + "/keys").read().split("\n")[1]
    r = subprocess.run([TOOL, "--trial", "--any-memory", "--list", HOST + "/models.json", "--key", key, "--to", tmp + "/app"], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, text=True)
    that("the app fetches it from the public address", r.returncode == 0 and subprocess.run(["cmp", "-s", f"{tmp}/app/fae-small@1/{m['file']}", model]).returncode == 0)

    # Stands in for Hugging Face's own package, to try what is done with its answer.
    os.makedirs(tmp + "/fake")
    with open(tmp + "/fake/huggingface_hub.py", "w") as f: f.write("import os\nclass HfApi:\n    def upload_folder(self, repo_id, folder_path, path_in_repo, commit_message):\n        assert sorted(os.listdir(folder_path))[0] == '0000'\n        return type('Done', (), {'oid': os.environ['OID']})\n    def repo_info(self, repo_id): return type('Info', (), {'sha': 'b' * 40})\n")
    expect("Hugging Face is named with its commit", run("send", "out", "--hugging-face", "fern/fae", PYTHONPATH=tmp + "/fake", OID="a" * 40), 0, f"https://huggingface.co/fern/fae/resolve/{'a' * 40}/{folder}/")
    expect("also when all of it was there", run("send", "out", "--hugging-face", "fern/fae", PYTHONPATH=tmp + "/fake", OID=""), 0, f"/resolve/{'b' * 40}/")
    expect("and never without one", run("send", "out", "--hugging-face", "fern/fae", PYTHONPATH=tmp + "/fake", OID="main"), 1, "did not say which commit")
finally:
    server.shutdown(); shutil.rmtree(tmp)
print("\nWRONG: " + ", ".join(failed) if failed else "\nall ok")
sys.exit(bool(failed))
