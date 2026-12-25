#!/usr/bin/env python3
"""Checks how the game draws a message's letters after the size command 0xFF01 with 200 (docs/re/text.md), on the first
message of the rival's mother as message_pages.py reaches her.

The run plays a copy of the ROM kept in .harness/scratch: the message's first four codes are the command there, so
that the letters after it, which stay, are its size. The box's first line is compared with the same letters of a copy
whose command says 100: rows 0 and 1 of the letters the same, each other row twice.

usage: run.sh tools/harness/message_tall.py ROM   about 20 s"""
import multiprocessing
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import message_pages as mp  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402

BANK, FIRST_KEY, KEY_ADD = 555, 0x91BD3, 0x493D
COPY = Path(__file__).resolve().parents[2] / ".harness/scratch/message_tall.nds"
LEFT, TOP, WIDTH, LINE = 16, 152, 208, 16  # the text's window


def copy_with(rom: bytes, percent: int) -> str:
    """A copy whose bank 555 begins its message 0 with the size command."""
    files = Rom(rom)
    bank = bytes(Narc(files.file({p: i for i, p in files.names.items()}["msgdata/pl_msg.narc"])).member(BANK))
    at = rom.find(bank)
    seed = struct.unpack_from("<H", bank, 2)[0]
    key = seed * 0x2FD & 0xFFFF
    offset = struct.unpack_from("<I", bank, 4)[0] ^ (key | key << 16)
    out, letter = bytearray(rom), FIRST_KEY & 0xFFFF
    for k, code in enumerate((0xFFFE, 0xFF01, 1, percent)):
        struct.pack_into("<H", out, at + offset + 2 * k, code ^ letter)
        letter = (letter + KEY_ADD) & 0xFFFF
    COPY.parent.mkdir(parents=True, exist_ok=True)
    COPY.write_bytes(out)
    return str(COPY)


def rows(rom: bytes, percent: int) -> list[bytes]:
    nds = mp.below_rivals_mother(copy_with(rom, percent))
    nds.press("a")
    top = mp.settle(nds)
    nds.close()
    return [top[((TOP + y) * mp.WIDTH + LEFT) * 3:((TOP + y) * mp.WIDTH + LEFT + WIDTH) * 3] for y in range(2 * LINE)]


def main() -> int:
    rom = Path(sys.argv[1]).read_bytes()
    # One emulator a process.
    with multiprocessing.get_context("spawn").Pool(1, maxtasksperchild=1) as pool:
        plain, tall = (pool.apply(rows, (rom, percent)) for percent in (100, 200))
    COPY.unlink()
    # The second line's letters are over the tall ones' lower part: the rows before it are compared.
    want = plain[:2] + [plain[2 + k // 2] for k in range(LINE - 2)]
    ok = tall[:LINE] == want and plain[:LINE] != want
    print(f"rows 0 and 1 once and each other row twice: {'ok' if ok else 'differs'}")
    below = sum(tall[y] != plain[y] for y in range(LINE, 2 * LINE))
    print(f"rows of the line below that differ: {below}")
    return 0 if ok and below else 1


if __name__ == "__main__":
    sys.exit(main())
