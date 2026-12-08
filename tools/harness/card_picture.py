#!/usr/bin/env python3
"""Opens the trainer card in the game (docs/design/trainer-card.md) from a save state and takes what the engine is
checked against: block 0 as the card reads it, the game's card record, and the upper screen.

Before the card opens, BLOCK=OFF:HEX writes bytes at block 0 + OFF and RECORD=ID:VALUE sets a record in section 20
(decrypted, changed, its checksum made again and encrypted, docs/re/trainer-card.md). X, DOWNS Downs (default 2; 3 with the Pokédex given) and
A open the card from the field menu; REC=OFF:HEX then changes the card record itself as it is built (break at 0x02071EDE, r5). With
BACK, A turns the card over. TAP=X,Y (repeatable) touches the lower screen at (X, Y) for 4 frames, 30 frames apart,
WAIT frames (default 120) after the card opens. The upper screen is taken FRAME frames (default 60) after the card opens, turns or
the last tap; with LOWER, the lower screen is taken and compared instead.

Writes BLOCKOUT=PATH (block 0, 0xCF18 bytes, after the changes), RECOUT=PATH (the 0x66C-byte record) and GAME=PATH.ppm
(the screen taken). With PICTURE=PATH.ppm (the engine's picture), every pixel must equal the game's at 5 bits a colour
but for the boxes SKIP=X0,Y0,X1,Y1; DIFF=PATH.ppm shows the game's screen with the differing pixels in magenta. Prints
the count and exits 1 if any differs. About 15 s, without the JIT.
usage: run.sh tools/harness/card_picture.py ROM STATE.dst [OPTION ...]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import Nds  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402

BLOCK0, BLOCK0_SIZE = 0x0227E1B0, 0xCF18
RECORDS, RECORDS_SIZE = 0x61B0, 0x1BC
RECORD_BREAK, RECORD_SIZE = 0x02071EDE, 0x66C


def crypt(section: bytearray, seed: int) -> None:
    for at in range(4, 0x1B8, 2):
        seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        struct.pack_into("<H", section, at, struct.unpack_from("<H", section, at)[0] ^ seed >> 16)


def set_record(nds: Nds, rid: int, value: int) -> None:
    section = bytearray(nds.read(BLOCK0 + RECORDS, RECORDS_SIZE))
    crypt(section, struct.unpack_from("<I", section, 0x1B8)[0])
    if rid < 0x47:
        struct.pack_into("<I", section, 4 * rid, value)
    else:
        struct.pack_into("<H", section, 0x11C + 2 * (rid - 0x47), value)
    struct.pack_into("<H", section, 0x1B8, sum(section[4:0x1B8]) & 0xFFFF)
    crypt(section, struct.unpack_from("<I", section, 0x1B8)[0])
    nds.write(BLOCK0 + RECORDS, bytes(section))


def main() -> int:
    rom, state = sys.argv[1], sys.argv[2]
    opts = sys.argv[3:]
    value = lambda key: next((a[len(key):] for a in opts if a.startswith(key)), None)  # noqa: E731
    values = lambda key: [a[len(key):] for a in opts if a.startswith(key)]  # noqa: E731
    nds = Nds(rom, jit=False)
    nds.load(state)
    nds.run(2)
    for patch in values("BLOCK="):
        off, data = patch.split(":")
        nds.write(BLOCK0 + int(off, 0), bytes.fromhex(data))
    for patch in values("RECORD="):
        rid, v = patch.split(":")
        set_record(nds, int(rid, 0), int(v, 0))
    if value("BLOCKOUT="):
        Path(value("BLOCKOUT=")).write_bytes(nds.read(BLOCK0, BLOCK0_SIZE))
    got = {}

    def built(*_):
        record = nds.register("r5")
        for patch in values("REC="):
            off, data = patch.split(":")
            nds.write(record + int(off, 0), bytes.fromhex(data))
        got["record"] = nds.read(record, RECORD_SIZE)

    nds.hook("exec", RECORD_BREAK, built)
    nds.press("x", frames=4, release=40)
    for _ in range(int(value("DOWNS=") or 2)):
        nds.press("down", frames=4, release=20)
    nds.press("a", frames=4, release=0)
    frame = int(value("FRAME=") or 60)
    if "BACK" in opts:
        nds.run(120)
        nds.press("a", frames=4, release=0)
    taps = values("TAP=")
    if taps:
        nds.run(int(value("WAIT=") or 120))
    for i, tap in enumerate(taps):
        x, y = (int(v) for v in tap.split(","))
        nds.touch(x, y)
        nds.run(4)
        nds.touch(None)
        if i + 1 < len(taps):
            nds.run(30)
    nds.run(frame - 2)
    nds.run(2, render=2)
    nds.hook("exec", RECORD_BREAK, None)
    if "record" not in got:
        print("card: the record was not built")
        return 1
    if value("RECOUT="):
        Path(value("RECOUT=")).write_bytes(got["record"])
    lower = "LOWER" in opts
    half = 256 * 192 * 3
    top = bytearray(nds.screens()[half:] if lower else nds.screens()[:half])
    if value("GAME="):
        Path(value("GAME=")).write_bytes(b"P6\n256 192\n255\n" + bytes(top))
    picture = value("PICTURE=")
    if not picture:
        nds.close()
        return 0
    w, h, rgb = read_ppm(picture)
    skips = [tuple(int(v) for v in s.split(",")) for s in values("SKIP=")]
    shown = differ = 0
    for y in range(h):
        for x in range(w):
            if any(x0 <= x < x1 and y0 <= y < y1 for x0, y0, x1, y1 in skips):
                continue
            ours, o = rgb[3 * (y * w + x):3 * (y * w + x) + 3], 3 * (y * 256 + x)
            shown += 1
            if any(a >> 3 != b >> 3 for a, b in zip(ours, top[o:o + 3])):
                differ += 1
                top[o:o + 3] = b"\xff\x00\xff"
    side = "lower screen" if lower else "back" if "BACK" in opts else "front"
    print(f"trainer card {side}: {differ} of {shown} pixels differ")
    if value("DIFF="):
        Path(value("DIFF=")).write_bytes(b"P6\n256 192\n255\n" + bytes(top))
    nds.close()
    return 1 if differ or not shown else 0


if __name__ == "__main__":
    sys.exit(main())
