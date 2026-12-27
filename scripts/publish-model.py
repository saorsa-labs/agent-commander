#!/usr/bin/env python3
"""Publishes a model for Fae. See models/README.md. To sign and to check it needs OpenSSL 3.

    publish-model.py cut MODEL.gguf --sha256 HASH --id fae-small --version 2027.01.1 --license Apache-2.0 --memory 8 --to DIR
    publish-model.py send DIR --public https://models.example.com       (R2_ENDPOINT, R2_BUCKET, R2_ACCESS_KEY_ID, R2_SECRET_ACCESS_KEY)
    publish-model.py send DIR --hugging-face OWNER/REPO                 (HF_TOKEN)
    publish-model.py check model.json [model.json] --tool build/fetch_model [--to model.json]
    publish-model.py sign [model.json ...] --key KEY.pem --keys models/keys --to models
    publish-model.py list models --keys models/keys [--tool build/fetch_model] [--public https://models.example.com]
    publish-model.py public KEY.pem

`cut` makes DIR/pieces and DIR/model.json, and `send` writes into model.json where the pieces are. `check` fetches the
whole model from each address as MootStone does. `sign` makes the list, on a computer that only you use; without a
model it gives the list that is there a new end. `list` checks the signed list with the keys that the app has, and with
--public puts it where the app looks. `public` says which public key belongs to a key. With --trial, addresses on this
machine are good enough.
"""
import argparse, contextlib, datetime, hashlib, hmac, http.server, json, os, re, subprocess, sys, tempfile, threading, time, urllib.error, urllib.parse, urllib.request

PIECE = 64 * 1024 * 1024
FORMAT = "mootstone-models/1"
LIST = "models.json"
FOREVER = "public, max-age=31536000, immutable"


def stop(why): sys.exit(f"publish-model: {why}")


def read(path):
    with open(path, "rb") as f: return f.read()


def write(path, data):
    """All of it or nothing."""
    with open(path + ".new", "wb") as f: f.write(data)
    os.replace(path + ".new", path)


def as_json(x): return (json.dumps(x, indent=2) + "\n").encode()


def pieces_of(path):
    with open(path, "rb") as f:
        while b := f.read(PIECE): yield b


def cut(o):
    for x in (o.id, o.version, os.path.basename(o.model)):
        if not re.fullmatch(r"(?!\.)(?!.*\.\.)[A-Za-z0-9._-]{1,80}", x): stop(f"{x!r} cannot be a name. Use letters, digits, '.', '-' and '_'.")
    if not o.license.strip(): stop("a model needs a licence.")
    if o.memory < 1: stop("--memory is in whole GB, from 1.")
    if os.path.exists(o.to): stop(f"{o.to} is there already.")
    with open(o.model, "rb") as f:
        if f.read(4) != b"GGUF": stop(f"{o.model} is not a GGUF model.")
    os.makedirs(o.to + "/pieces")
    pieces, whole = [], hashlib.sha256()
    for n, b in enumerate(pieces_of(o.model)):
        whole.update(b)
        write(f"{o.to}/pieces/{n:04}", b)
        pieces.append({"size": len(b), "sha256": hashlib.sha256(b).hexdigest()})
    found = whole.hexdigest()
    # Without a model.json nothing can be sent.
    if found != o.sha256.lower(): stop(f"{o.model} is not the model you named. Its SHA-256 is {found}.")
    m = {"id": o.id, "version": o.version, "file": os.path.basename(o.model), "size": sum(p["size"] for p in pieces), "sha256": found, "license": o.license, "min_memory_gb": o.memory, "pieces": pieces, "mirrors": []}
    write(o.to + "/model.json", as_json(m))
    print(f"{len(pieces)} pieces, {m['size']} bytes, in {o.to}")


# Cloudflare R2 speaks the S3 protocol. This is all of it that is needed here.

def authorization(method, host, path, headers, body_hash, key_id, secret, when, region="auto"):
    """The header that signs one request, as version 4 of Amazon's signatures says."""
    day, scope = when[:8], f"{when[:8]}/{region}/s3/aws4_request"
    signed = {k.lower(): v for k, v in headers.items()} | {"host": host, "x-amz-date": when, "x-amz-content-sha256": body_hash}
    names = ";".join(sorted(signed))
    request = "\n".join([method, path, "", *(f"{k}:{signed[k]}" for k in sorted(signed)), "", names, body_hash])
    text = "\n".join(["AWS4-HMAC-SHA256", when, scope, hashlib.sha256(request.encode()).hexdigest()])
    key = b"AWS4" + secret.encode()
    for part in (day, region, "s3", "aws4_request"): key = hmac.digest(key, part.encode(), "sha256")
    return f"AWS4-HMAC-SHA256 Credential={key_id}/{scope},SignedHeaders={names},Signature={hmac.new(key, text.encode(), 'sha256').hexdigest()}"


class Stay(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a): return None     # a signed request goes to one place only


class R2:
    def __init__(self):
        missing = [k for k in ("R2_ENDPOINT", "R2_BUCKET", "R2_ACCESS_KEY_ID", "R2_SECRET_ACCESS_KEY") if not os.environ.get(k)]
        if missing: stop(f"not set: {', '.join(missing)}")
        self.end, self.bucket, self.id, self.secret = (os.environ[k] for k in ("R2_ENDPOINT", "R2_BUCKET", "R2_ACCESS_KEY_ID", "R2_SECRET_ACCESS_KEY"))
        u = urllib.parse.urlsplit(self.end)
        if not safe(self.end) or u.path.strip("/"): stop("R2_ENDPOINT has to be https://ACCOUNT.r2.cloudflarestorage.com")
        self.host = u.netloc
        self.open = urllib.request.build_opener(Stay).open

    def put(self, name, body, headers):
        """Whether it was written. False means that something was there and was not to be replaced."""
        path, sha = urllib.parse.quote(f"/{self.bucket}/{name}"), hashlib.sha256(body).hexdigest()
        for wait in (2, 4, 8, 16, None):
            when = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
            sent = headers | {"x-amz-date": when, "x-amz-content-sha256": sha, "Authorization": authorization("PUT", self.host, path, headers, sha, self.id, self.secret, when)}
            try:
                self.open(urllib.request.Request(self.end.rstrip("/") + path, body, sent, method="PUT"), timeout=300).close()
                return True
            except urllib.error.HTTPError as e:
                if e.code == 412: return False
                why = f"{e.code} {e.reason}"
                if e.code < 500 and e.code not in (408, 409, 429): stop(f"{name} was refused: {why}")
            except OSError as e: why = str(e)
            if wait is None: stop(f"{name} could not be sent: {why}")
            print(f"{name}: {why}. Again in {wait} s.", flush=True)
            time.sleep(wait)


def safe(url): return url.startswith("https://") or url.startswith("http://127.0.0.1:")


def send(o):
    m = json.loads(read(o.dir + "/model.json"))
    for n, p in enumerate(m["pieces"]):
        if hashlib.sha256(read(f"{o.dir}/pieces/{n:04}")).hexdigest() != p["sha256"]: stop(f"piece {n:04} is not as it was cut.")
    # The hash in the name keeps two different files apart, whatever they are called.
    folder = f"{m['id']}/{m['version']}/{m['sha256'][:16]}"
    if o.public is not None:
        if not safe(o.public): stop("--public has to begin with https://")
        r2 = R2()
        for n in range(len(m["pieces"])):
            new = r2.put(f"{folder}/{n:04}", read(f"{o.dir}/pieces/{n:04}"), {"Cache-Control": FOREVER, "Content-Type": "application/octet-stream", "If-None-Match": "*"})
            # A piece that is there is whole, since R2 takes none whose hash is wrong. `check` reads them all again.
            print(f"{n:04} {'sent' if new else 'was there already'}", flush=True)
        at = f"{o.public.rstrip('/')}/{folder}/"
    else:
        if not re.fullmatch(r"[\w.-]+/[\w.-]+", o.hugging_face): stop("--hugging-face has to be OWNER/REPO")
        from huggingface_hub import HfApi
        done = HfApi().upload_folder(repo_id=o.hugging_face, folder_path=o.dir + "/pieces", path_in_repo=folder, commit_message=f"{m['id']} {m['version']}")
        # When all of it was there already there may be no new commit.
        commit = done.oid or HfApi().repo_info(o.hugging_face).sha
        if not re.fullmatch(r"[0-9a-f]{40}", commit or ""): stop("Hugging Face did not say which commit this is.")
        at = f"https://huggingface.co/{o.hugging_face}/resolve/{commit}/{folder}/"
    if at not in m["mirrors"]: m["mirrors"].append(at)
    write(o.dir + "/model.json", as_json(m))
    print(at)


def openssl(*a, **k):
    try: return subprocess.run(["openssl", *a], check=True, stdout=subprocess.PIPE, **k).stdout
    except (OSError, subprocess.CalledProcessError): stop("openssl could not do this. It has to be OpenSSL 3 or newer, and the key an Ed25519 key.")


def public_of(key): return openssl("pkey", "-in", key, "-pubout", "-outform", "DER")[-32:].hex()


def make_list(models, days, after=0):
    """The number is the time, so it rises without a record of it, unless the clock was wrong before."""
    now = datetime.datetime.now(datetime.timezone.utc)
    return as_json({"format": FORMAT, "sequence": max(int(now.timestamp()), after + 1), "expires": (now + datetime.timedelta(days=days)).strftime("%Y-%m-%dT%H:%M:%SZ"), "models": models})


def signature(path, key): return openssl("pkeyutl", "-sign", "-rawin", "-inkey", key, "-in", path).hex().encode() + b"\n"


def together(files):
    """The models in these files. The same model with other mirrors is one model."""
    found = {}
    for f in files:
        m = json.loads(read(f))
        if not m["mirrors"]: stop(f"{f} has not been sent anywhere.")
        old = found.setdefault(m["id"], m)
        if {**old, "mirrors": 0} != {**m, "mirrors": 0}: stop(f"{f} is another {m['id']}. A list has one of each.")
        old["mirrors"] = list(dict.fromkeys(old["mirrors"] + m["mirrors"]))
    return list(found.values())


@contextlib.contextmanager
def served(files):
    """A server on this machine with these files, for as long as it is needed."""
    class One(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a): pass

        def do_GET(self):
            body = files.get(self.path)
            self.send_response(404 if body is None else 200)
            self.send_header("Content-Length", str(len(body or b""))); self.end_headers(); self.wfile.write(body or b"")
    s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), One)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    try: yield f"http://127.0.0.1:{s.server_port}/{LIST}"
    finally: s.shutdown(); s.server_close()


def fetch(tool, data, mark, key, model):
    """Fetches one model with the app's own code, which checks the list, the signature and every byte."""
    with tempfile.TemporaryDirectory(prefix="publish-model-") as to, served({f"/{LIST}": data, f"/{LIST}.sig": mark}) as url:
        if subprocess.run([os.path.abspath(tool), "--trial", "--list", url, "--key", key, "--any-memory", "--id", model, "--to", to], stdin=subprocess.DEVNULL).returncode: stop(f"{model} could not be fetched.")


def each_mirror(tool, models):
    """The app stops at the first address that works, so each is tried in a list of its own."""
    with tempfile.TemporaryDirectory(prefix="publish-model-") as t:
        openssl("genpkey", "-algorithm", "ed25519", "-out", t + "/key")
        key = "trial:" + public_of(t + "/key")
        for m in models:
            for at in m["mirrors"]:
                print(f"{m['id']} {m['version']} from {at}", flush=True)
                data = make_list([{**m, "mirrors": [at]}], 1)
                write(t + "/list", data)
                fetch(tool, data, signature(t + "/list", t + "/key"), key, m["id"])


def real(models, trial):
    for m in models:
        for x in m["mirrors"]:
            if not (safe(x) if trial else x.startswith("https://")) or not x.endswith("/"): stop(f"{x} has to begin with https:// and end with /")


def check(o):
    models = together(o.models)
    if len(models) != 1: stop("name the files of one model.")
    real(models, o.trial)
    each_mirror(o.tool, models)
    if o.to: write(o.to, as_json(models[0]))


def sign(o):
    path = f"{o.to}/{LIST}"
    old = {"sequence": 0, "models": []}
    if os.path.exists(path):
        # What is signed again has to be what was signed before.
        believed(o.to, o.keys)
        old = json.loads(read(path))
    new = together(o.models)
    # What is in the list already stays there, unless this is a new version of it.
    models = [m for m in old["models"] if m["id"] not in [n["id"] for n in new]] + new
    if not models: stop("there is no model to sign.")
    real(models, o.trial)
    for m in models:
        print(f"{m['id']} {m['version']}, {m['size']} bytes, {m['license']}, for {m['min_memory_gb']} GB\n  SHA-256 {m['sha256']}\n  " + "\n  ".join(m["mirrors"]))
    print(f"Every copy of MootStone that knows this key will believe this, for {o.days} days.", flush=True)
    os.makedirs(o.to, exist_ok=True)
    draft = path + ".draft"
    write(draft, make_list(models, o.days, old["sequence"]))
    write(path + ".sig", signature(draft, o.key))
    os.replace(draft, path)
    print(f"{path} and {path}.sig are ready.")


def get(url):
    """What is there now, past every cache, or nothing."""
    try:
        with urllib.request.urlopen(urllib.request.Request(f"{url}?{time.time_ns()}", headers={"User-Agent": "mootstone-publish"}), timeout=60) as r: return r.read(1 << 20)
    except urllib.error.HTTPError as e:
        if e.code == 404: return None
        stop(f"{url} answered {e.code}.")
    except OSError as e: stop(f"{url} could not be read: {e}")


def list_(o):
    data, mark, key = believed(o.dir, o.keys)
    new = json.loads(data)
    if not new["models"]: stop("the list has no models.")
    real(new["models"], o.trial)
    if o.tool:
        each_mirror(o.tool, new["models"])
        for m in new["models"]: fetch(o.tool, data, mark, key, m["id"])
    if o.public is None: return
    if not safe(o.public): stop("--public has to begin with https://")
    at, r2 = f"{o.public.rstrip('/')}/{LIST}", R2()
    there = get(at)
    if there and there != data and json.loads(there)["sequence"] >= new["sequence"]: stop("the list that is there is newer.")
    # Between these two nobody can fetch a model, which is why it may be run again.
    for name, body in ((LIST + ".sig", mark), (LIST, data)): r2.put(name, body, {"Cache-Control": "no-store", "Content-Type": "application/octet-stream"})
    for _ in range(10):
        if get(at) == data and get(at + ".sig") == mark: print(f"{at} is published."); return
        time.sleep(3)
    stop(f"{at} is still the one from before. Run this again now: until the list and its signature belong together, nobody can fetch a model.")


def believed(folder, keys):
    """The list in a folder, its signature, and which of the keys it is signed with."""
    data, mark = read(f"{folder}/{LIST}"), read(f"{folder}/{LIST}.sig")
    if not openssl("version").startswith(b"OpenSSL ") or int(openssl("version").split()[1].split(b".")[0]) < 3: stop("this needs OpenSSL 3 or newer.")
    for k in read(keys).decode().splitlines():
        if k and not k.startswith("#") and signed_by(data, mark, k): return data, mark, k
    stop(f"the list in {folder} is not signed with a key in {keys}.")


def signed_by(data, mark, key):
    name, _, hexed = key.partition(":")
    if not name or not re.fullmatch(r"[0-9a-f]{64}", hexed): stop(f"{key!r} is not NAME:PUBLIC-KEY.")
    with tempfile.TemporaryDirectory(prefix="publish-model-") as t:
        write(t + "/key", bytes.fromhex("302a300506032b6570032100" + hexed)); write(t + "/data", data)
        try: write(t + "/sig", bytes.fromhex(mark.decode().strip()))
        except ValueError: stop("the signature cannot be read.")
        return subprocess.run(["openssl", "pkeyutl", "-verify", "-rawin", "-pubin", "-keyform", "DER", "-inkey", t + "/key", "-in", t + "/data", "-sigfile", t + "/sig"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(required=True, metavar="STEP")
    c = s.add_parser("cut"); c.set_defaults(do=cut); c.add_argument("model"); c.add_argument("--memory", type=int, required=True)
    for x in ("--sha256", "--id", "--version", "--license", "--to"): c.add_argument(x, required=True)
    c = s.add_parser("send"); c.set_defaults(do=send); c.add_argument("dir"); g = c.add_mutually_exclusive_group(required=True); g.add_argument("--public"); g.add_argument("--hugging-face")
    c = s.add_parser("check"); c.set_defaults(do=check); c.add_argument("models", nargs="+"); c.add_argument("--tool", required=True); c.add_argument("--to"); c.add_argument("--trial", action="store_true")
    c = s.add_parser("public"); c.set_defaults(do=lambda o: print(public_of(o.key))); c.add_argument("key")
    c = s.add_parser("sign"); c.set_defaults(do=sign); c.add_argument("models", nargs="*"); c.add_argument("--key", required=True); c.add_argument("--keys", required=True); c.add_argument("--to", required=True); c.add_argument("--days", type=int, default=400); c.add_argument("--trial", action="store_true")
    c = s.add_parser("list"); c.set_defaults(do=list_); c.add_argument("dir"); c.add_argument("--keys", required=True); c.add_argument("--tool"); c.add_argument("--public"); c.add_argument("--trial", action="store_true")
    o = p.parse_args(); o.do(o)


if __name__ == "__main__": main()
