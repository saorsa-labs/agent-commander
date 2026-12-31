#!/usr/bin/env python3
"""Speaks recorded sound to mootstone-ear as the app does, at the speed of speech, and looks at what it answers.

    scripts/try-ear.py build/mootstone-ear MODEL.gguf speech.wav [more.wav ...]

The files have to be 16-bit, mono and 16 kHz. No microphone is opened. The first six seconds of each are used.
"""
import array, struct, subprocess, sys, threading, time, wave

if len(sys.argv) < 4: sys.exit(__doc__)
program = subprocess.Popen(sys.argv[1:3], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
began, lines = time.time(), []
def read():
    for line in program.stdout: lines.append((time.time(), line.decode().rstrip("\n")))
threading.Thread(target=read, daemon=True).start()

def tell(letter, body=b""): program.stdin.write(letter + struct.pack("<I", len(body)) + body)
def begin(n): tell(b"B", struct.pack("<I", n))
def sound(path):
    with wave.open(path) as w:
        assert (w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, 16000), f"{path}: 16-bit, mono, 16 kHz"
        return array.array("f", [x / 32768 for x in array.array("h", w.readframes(16000 * 6))]).tobytes()
def wait(start, most=10):
    until = time.time() + most
    while time.time() < until:
        for at, line in list(lines):
            if line == start or line.startswith(start + " "): return at, line
        time.sleep(0.002)
    sys.exit(f"it never said {start!r}, but {[l for _, l in lines]}")

print(f"ready after {wait('ready', 60)[0] - began:.2f} s")
for n, path in enumerate(sys.argv[3:], 1):
    heard, start = sound(path), time.time()
    begin(n)
    for at in range(0, len(heard), 6400):
        tell(b"S", heard[at:at + 6400])
        time.sleep(0.1)
    let_go = time.time()
    tell(b"E")
    at, line = wait(f"said {n}")
    parts = [t for t, l in lines if l.startswith(f"part {n} ")]
    first = f"first words after {parts[0] - start:.2f} s" if parts else "no words before the end"
    print(f"{path}: {first}, all of it {(at - let_go) * 1e3:.0f} ms after the end: {line.split(' ', 2)[2]!r}")
    assert len(line.split(" ", 2)[2].split()) > 2

one = sound(sys.argv[3])
begin(90); tell(b"S", one); tell(b"X")
begin(91); tell(b"E")
assert wait("said 91")[1].strip() == "said 91", "silence is not words"
assert not any(l.startswith("said 90") for _, l in lines), "what was dropped is never said"
program.stdin.close()
assert program.wait(5) == 0
print("ok: what is dropped stays unsaid, silence is empty, and it ends with the app")
