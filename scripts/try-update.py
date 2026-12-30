#!/usr/bin/env python3
"""Has a small program replace itself as MootStone does, with real files and programs: on Linux and Windows, in about a
minute. It downloads nothing, and its key is made for this run only.

    python3 scripts/try-update.py
"""
import hashlib, os, pathlib, platform, shutil, signal, subprocess, sys, tempfile, time

ROOT = pathlib.Path(__file__).resolve().parent.parent
WINDOWS = os.name == "nt"
EXE = ".exe" if WINDOWS else ""
TARGET = "windows-x64" if WINDOWS else "linux-arm64" if platform.machine() == "aarch64" else "linux-x64"
PROBE = ROOT / "fixtures/renewal-probe/version.blood"
BASH = os.environ.get("BASH_PROGRAM") or shutil.which("bash")


def run(*args, **more):
    return subprocess.run([str(a) for a in args], check=True, **more)


def folder(top, version, program):
    """What a package of `version` holds."""
    at = top / "MootStone"
    shutil.rmtree(at, ignore_errors=True)
    (at / f"parts-{version}").mkdir(parents=True)
    shutil.copy2(program, at / f"mootstone{EXE}")
    (at / f"parts-{version}/helper").write_text(version)
    return at


def packed(work, version, program, signer):
    folder(work / "make", version, program)
    if WINDOWS:
        file = work / f"MootStone-{version}-{TARGET}.zip"
        run("7z", "a", "-tzip", "-bso0", file, "MootStone", cwd=work / "make")
    else:
        file = work / f"MootStone-{version}-{TARGET}.tar.gz"
        run("tar", "--format=ustar", "--owner=0", "--group=0", "--numeric-owner", "-C", work / "make", "-czf", file, "MootStone")
    run(BASH, "scripts/sign-update.sh", signer, file.as_posix(), cwd=ROOT)
    return file


def new_key(work):
    """Makes a key as releases have one, for gpg to use from here on, and gives its fingerprint and its modulus."""
    home = work / "keys"
    home.mkdir(mode=0o700)
    # The gpg that comes with Git for Windows reads paths in its own way.
    os.environ["GNUPGHOME"] = run(BASH, "-c", 'cygpath -u "$1"', "-", home, capture_output=True, text=True).stdout.strip() if WINDOWS else str(home)
    gpg = 'gpg --batch --quiet --pinentry-mode loopback --passphrase "" --quick-generate-key "try-update" rsa4096 sign 1d && gpg --batch --export'
    out = run(BASH, "-c", gpg, stdout=subprocess.PIPE).stdout
    assert out[0] == 0x99, out[:4]
    size = int.from_bytes(out[1:3], "big")
    # Three bytes of header, then the version, when it was made, the kind, and the number of bits before the modulus.
    return hashlib.sha1(out[:3 + size]).hexdigest().upper(), out[11:523].hex()


def main():
    blood = os.environ.get("BLOOD") or shutil.which("blood") or sys.exit("There is no blood here.")
    work = pathlib.Path(tempfile.mkdtemp(prefix="try-update-")).resolve()
    before = PROBE.read_text()
    try:
        programs = {}
        for version, fault in (("0.0.1", ""), ("0.0.2", ""), ("0.0.3", "breaks"), ("0.0.4", "hangs")):
            PROBE.write_text(f'namespace renewal_probe.version\npub const VERSION: str = "{version}"\npub const FAULT: str = "{fault}"\n')
            programs[version] = work / f"probe-{version}{EXE}"
            run(blood, "build", "fixtures/renewal-probe", "-o", programs[version], cwd=ROOT, stdout=subprocess.DEVNULL)
            if WINDOWS:
                run(sys.executable, "scripts/windows_gui.py", programs[version], cwd=ROOT)
    finally:
        PROBE.write_text(before)
    signer, key = new_key(work)

    room = work / "a home with spaces/update"
    room.mkdir(parents=True)
    live = folder(work / "a home with spaces", "0.0.1", programs["0.0.1"])
    app = live / f"mootstone{EXE}"

    def log(at=room):
        at = work / at / "log"
        return at.read_text().splitlines() if at.exists() else []

    def start(*more, code=0):
        got = subprocess.run([str(app), str(room), key, *map(str, more)], timeout=120).returncode
        assert got == code, (got, log())

    def until(line, times=1, at=room):
        end = time.time() + 100
        while log(at).count(line) < times:
            assert time.time() < end, ("never: " + line, log(at))
            time.sleep(0.2)

    def lies():
        return sorted(x.name for x in live.iterdir())

    def beside(version):
        return [f"mootstone{EXE}", f"parts-{version}"]

    start()
    until("0.0.1 tidied")
    two = packed(work, "0.0.2", programs["0.0.2"], signer)

    # Changed on its way.
    bad = work / f"other/{two.name}"
    bad.parent.mkdir()
    bad.write_bytes(two.read_bytes() + b"\0")
    shutil.copy(f"{two}.sig", f"{bad}.sig")
    start(bad, "0.0.2", code=1)
    assert "signature" in log()[-1], log()

    start(two, "0.0.2")
    assert lies() == beside("0.0.1"), lies()
    # Another window of the old one is open meanwhile, and its program runs from the file that is replaced.
    other = subprocess.Popen([str(app), str(work / "elsewhere"), key, "wait"])
    until("0.0.1 is well", at="elsewhere")
    start()
    until("0.0.2 is new and well")
    until("0.0.2 tidied")
    assert other.poll() is None
    assert (live / "parts-0.0.1/helper").exists()
    other.wait(timeout=60)
    assert app.read_bytes() == programs["0.0.2"].read_bytes()
    start()
    start()
    assert lies() == beside("0.0.2"), lies()
    assert (live / "parts-0.0.2/helper").read_text() == "0.0.2"

    # One that breaks gives way to the one before, with its parts.
    start(packed(work, "0.0.3", programs["0.0.3"], signer), "0.0.3")
    count = log().count("0.0.2 is well")
    start()
    until("0.0.3 breaks")
    until("0.0.2 is well", count + 1)
    time.sleep(3)
    assert app.read_bytes() == programs["0.0.2"].read_bytes()
    start()
    assert lies() == beside("0.0.2"), (lies(), log())

    # The power fails after one that hangs has come into place, and the next start is much later.
    start(packed(work, "0.0.4", programs["0.0.4"], signer), "0.0.4")
    starter = subprocess.Popen([str(app), str(room), key])
    end = time.time() + 60
    while not (hangs := [l for l in log() if l.startswith("0.0.4 hangs ")]):
        assert time.time() < end, log()
        time.sleep(0.1)
    starter.kill()
    os.kill(int(hangs[0].split()[-1]), signal.SIGTERM)
    starter.wait()
    time.sleep(1)
    assert app.read_bytes() == programs["0.0.4"].read_bytes()
    count = log().count("0.0.2 is well")
    (room / "later").write_text("200")
    start()
    until("0.0.2 is well", count + 1)
    time.sleep(3)
    start()
    assert lies() == beside("0.0.2"), (lies(), log())

    if WINDOWS:
        start("look", sys.executable)
        assert log()[-1] == "0.0.2 console 0 path false root false", log()[-1]
    print("\n".join(log()))
    print("ok: it replaced itself, and went back when the new one broke")
    shutil.rmtree(work, ignore_errors=True)


main()
