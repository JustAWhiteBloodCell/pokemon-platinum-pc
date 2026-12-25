#!/usr/bin/env python3
"""The lists of picture keys in fldeff.narc (docs/re/encounters.md, Its pictures): every member of the archive with no
tag is a u32 count, that many u16 frames that rise from 0, then a byte each for the texture and the palette.
Prints numbers only. usage: check_picture_keys.py ROM.nds"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ndsfs  # noqa: E402

ARCHIVE = 307   # data/mmodel/fldeff.narc
TAGS = (b"BMD0", b"BTX0", b"BCA0", b"BMA0", b"BTA0", b"BTP0", b"BVA0")


def keys(member: bytes) -> list[tuple[int, int, int]]:
    count, = struct.unpack_from("<I", member)
    if count == 0 or len(member) != 4 + 4 * count:
        raise ndsfs.Malformed(f"{count} keys in {len(member)} bytes")
    frames = struct.unpack_from(f"<{count}H", member, 4)
    if frames[0] != 0 or any(a >= b for a, b in zip(frames, frames[1:])):
        raise ndsfs.Malformed(f"frames {frames}")
    textures, palettes = member[4 + 2 * count:4 + 3 * count], member[4 + 3 * count:]
    return list(zip(frames, textures, palettes))


def main() -> int:
    rom = ndsfs.Rom(Path(sys.argv[1]).read_bytes())
    archive = ndsfs.Narc(rom.file(ARCHIVE))
    good, bad = 0, 0
    for k in range(archive.count):
        member = bytes(archive.member(k))
        if member[:4] in TAGS:
            continue
        try:
            read = keys(member)
        except (ndsfs.Malformed, struct.error) as e:
            bad += 1
            print(f"member {k}: {e}")
            continue
        good += 1
        print(f"member {k}: {len(read)} keys to frame {read[-1][0]}, textures to {max(t for _, t, _ in read)}")
    print(f"{good} good, {bad} bad")
    return 1 if bad or not good else 0


if __name__ == "__main__":
    sys.exit(main())
