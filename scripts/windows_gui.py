"""Marks a Windows program as one with windows, so that no black console opens with it.

Blood 0.0.28 only makes console programs. Usage: windows_gui.py FILE.exe
"""
import struct
import sys

CONSOLE, GUI = 3, 2
SUBSYSTEM = 4 + 20 + 68  # after the signature and the COFF header, in the optional header

with open(sys.argv[1], "r+b") as f:
    f.seek(0x3C)
    at = struct.unpack("<I", f.read(4))[0]
    f.seek(at)
    if f.read(4) != b"PE\0\0":
        sys.exit("not a Windows program")
    f.seek(at + SUBSYSTEM)
    if struct.unpack("<H", f.read(2))[0] not in (CONSOLE, GUI):
        sys.exit("neither a console program nor one with windows")
    f.seek(at + SUBSYSTEM)
    f.write(struct.pack("<H", GUI))
