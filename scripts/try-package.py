#!/usr/bin/env python3
"""Looks a package for Windows or Linux over, unpacks it into an empty home and starts what is in it. It stays off the
network: the app only draws its invented home. On Linux it needs a screen, such as `xvfb-run`.

    python3 scripts/try-package.py dist/MootStone-VERSION-TARGET.tar.gz
"""
import os, pathlib, re, shutil, struct, subprocess, sys, tarfile, tempfile, time, zipfile, zlib

# What every Windows 10 and 11 has. Anything else would have to be installed first.
SYSTEM = {"advapi32", "avrt", "bcrypt", "bcryptprimitives", "cfgmgr32", "combase", "comctl32", "comdlg32", "crypt32", "d2d1", "d3d11", "d3d12",
          "d3dcompiler_47", "dcomp", "dwmapi", "dwrite", "dxgi", "gdi32", "imm32", "iphlpapi", "kernel32", "mfplat", "ncrypt", "ntdll", "ole32",
          "oleaut32", "opengl32", "powrprof", "propsys", "psapi", "rpcrt4", "secur32", "shell32", "shcore", "shlwapi", "ucrtbase", "uiautomationcore",
          "user32", "userenv", "uxtheme", "version", "winhttp", "winmm", "wintrust", "ws2_32", "wtsapi32"}
MOST = 64 * 1024 * 1024  # `FILE_MAX` in packages/upkeep/offer.blood


def dlls(file):
    """The libraries that a Windows program cannot start without, and whether it is one with windows."""
    b = file.read_bytes()
    pe = struct.unpack_from("<I", b, 0x3C)[0]
    count, size = struct.unpack_from("<H12xH", b, pe + 6)
    opt = pe + 24
    parts = [struct.unpack_from("<4I", b, opt + size + 40 * i + 8) for i in range(count)]

    def at(rva):
        return next(rva - va + raw for _, va, length, raw in parts if va <= rva < va + length)

    out, entry = set(), at(struct.unpack_from("<I", b, opt + 120)[0])
    while name := struct.unpack_from("<I", b, entry + 12)[0]:
        start = at(name)
        out.add(b[start:b.index(b"\0", start)].decode().lower().removesuffix(".dll"))
        entry += 20
    return out, struct.unpack_from("<H", b, opt + 68)[0] == 2


def size_and_colours(png):
    """How big the picture is, and how many different bytes it has, unpacked: hardly any when nothing was drawn."""
    b, at, data = png.read_bytes(), 8, b""
    size = struct.unpack_from(">II", b, 16)
    while at < len(b):
        length, kind = struct.unpack_from(">I4s", b, at)
        if kind == b"IDAT":
            data += b[at + 8:at + 8 + length]
        at += length + 12
    return size, len(set(zlib.decompress(data)))


def main():
    file = pathlib.Path(sys.argv[1]).resolve()
    out = pathlib.Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None
    version, target = re.fullmatch(r"MootStone-(\d+\.\d+\.\d+(?:-pre\.\d+)?)-(windows-x64|linux-x64|linux-arm64)\.(?:zip|tar\.gz)", file.name).groups()
    windows = target.startswith("windows")
    exe = ".exe" if windows else ""
    assert file.stat().st_size < MOST, "too big for the app to fetch by itself"
    top = pathlib.Path(tempfile.mkdtemp(prefix="try package ")).resolve()
    (zipfile.ZipFile(file) if windows else tarfile.open(file)).extractall(top)
    app = top / "MootStone"
    parts = app / f"parts-{version}"
    assert [x.name for x in top.iterdir()] == ["MootStone"]
    assert sorted(x.name for x in app.iterdir()) == [f"mootstone{exe}", parts.name]
    print("holds:", ", ".join(f"{x.name} {x.stat().st_size / 1e6:.1f} MB" for x in [app / f"mootstone{exe}", *sorted(parts.iterdir())]))
    assert {"LICENSE", "NOTICE", f"mootstone-ear{exe}", *([] if windows else ["x0x-lend"])} <= {x.name for x in parts.iterdir()}

    faults = []
    programs = [app / f"mootstone{exe}", parts / f"mootstone-ear{exe}"]
    if windows:
        for p in programs:
            needs, gui = dlls(p)
            strange = {x for x in needs if x not in SYSTEM and not x.startswith("api-ms-win-")}
            if strange:
                faults.append(f"{p.name} needs {strange}, which not every Windows has")
            if not gui:
                faults.append(f"{p.name} would open a console")
    else:
        every = [p for p in (*programs, parts / "x0x-lend") if p.exists()]
        for p in every:
            found = subprocess.run(["ldd", p], capture_output=True, text=True).stdout
            assert "not found" not in found, found
        ours = next(l for l in subprocess.run(["ldd", programs[0]], capture_output=True, text=True).stdout.splitlines() if "libwgpu_native" in l)
        assert str(parts) in ours, "it does not use its own library: " + ours
        needs = max(tuple(map(int, v.split(b"."))) for p in every for v in re.findall(rb"GLIBC_(\d+\.\d+)", p.read_bytes()))
        print("needs glibc", ".".join(map(str, needs)))
        assert needs <= (2, 39), "too new for Ubuntu 24.04"

    home = top / "home"
    home.mkdir()
    env = {k: v for k, v in os.environ.items() if k.upper() in ("DISPLAY", "XAUTHORITY", "LANG", "SYSTEMROOT", "WINDIR", "SYSTEMDRIVE", "TEMP", "TMP", "PROGRAMDATA")}
    env |= {"PATH": env["SYSTEMROOT"] + "\\system32" if windows else "/usr/bin:/bin", "HOME": str(home), "USERPROFILE": str(home), "APPDATA": str(home), "LOCALAPPDATA": str(home)}
    picture = top / "loch.png"
    got = subprocess.run([programs[0], "--picture", picture], env=env, cwd=home, capture_output=True, text=True, timeout=100)
    print(got.stdout + got.stderr, end="")
    assert picture.exists(), "it drew nothing"
    size, many = size_and_colours(picture)
    print("drew", size)
    assert size[0] > 600 and many > 100, (size, many)
    # Opened as a person opens it, but with no x0x where it looks, so that it does not fetch and start one.
    kept = home / ("MootStone" if windows else ".local/share/MootStone") / "home.json"
    window = subprocess.Popen([programs[0], "--data-dir", home / "nothing-here"], env=env, cwd=home, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    end = time.time() + 60
    while not kept.exists():
        assert window.poll() is None, ("it closed by itself", window.poll())
        assert time.time() < end, ("it keeps nothing", [str(x.relative_to(home)) for x in home.rglob("*")])
        time.sleep(0.2)
    time.sleep(3)
    assert window.poll() is None, ("it closed by itself", window.poll())
    window.kill()
    window.wait()
    print("opened, and keeps its things in", kept.parent.name)
    said = subprocess.run([programs[1], "no-such-model"], stdin=subprocess.DEVNULL, env=env, capture_output=True, text=True, timeout=60).stdout
    assert said.startswith("bad 0 "), said
    if out:
        shutil.copy(picture, out)
    shutil.rmtree(top, ignore_errors=True)
    assert not faults, faults
    print("ok:", file.name)


main()
