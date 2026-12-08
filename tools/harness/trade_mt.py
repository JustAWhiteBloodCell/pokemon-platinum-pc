"""The trade demo and the game's generators (docs/re/rng.md, G2; trade.md, The demo): as trade_ball.py, trade 2 from
the house state. The main generator's word (0x021BFB14) and the Mersenne twister's 624 words (0x021BFB18) are read
on the demo's frames 500 (phase 0), 1150 (after phase 1) and 2900 (after the exit), and compared with a twister
seeded with SEED (0x035947D1), as seeded or twisted up to five times, and checked for a fresh seeding from its own
first word. Run twice: with the game's twister, and with a chosen table (CHOSEN seeded, twisted once) written over
it at frame 500. Expected both times: phase 1 leaves SEED twisted once, and after the exit the table is seeded from
the next output the twister at 500 would give (index NEXT): the demo draws one word before its own reseed and
seeds the twister with it at its end. About 2 minutes.
usage: run.sh trade_mt.py ROM
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

TRADE, GIVEN_LEVEL, INIT = 2, 17, 0x02246C20
LCG, TABLE, WORDS, SEED = 0x021BFB14, 0x021BFB18, 624, 0x035947D1
NEXT = 2  # a new game draws twice after the introduction's reseed (rng.md, G2)
CHOSEN = 0x12345678
READ_AT = {500: "other", 1150: "twisted 1 times", 2900: "fresh"}


def seeded(seed: int) -> list[int]:
    w = [seed]
    for i in range(1, WORDS):
        w.append((1812433253 * (w[-1] ^ (w[-1] >> 30)) + i) & 0xFFFFFFFF)
    return w


def twisted(w: list[int]) -> list[int]:
    w = list(w)
    for i in range(WORDS):
        y = (w[i] & 0x80000000) | (w[(i + 1) % WORDS] & 0x7FFFFFFF)
        w[i] = w[(i + 397) % WORDS] ^ (y >> 1) ^ (0x9908B0DF if y & 1 else 0)
    return w


def temper(y: int) -> int:
    y ^= y >> 11
    y ^= (y << 7) & 0x9D2C5680
    y ^= (y << 15) & 0xEFC60000
    return y ^ (y >> 18)


def trade(rom: str, written: list[int] | None) -> bool:
    """One trade from the house state; with `written`, that table goes over the game's at frame 500."""
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    init = [None]

    def on73(addr, size):
        script = (struct.pack("<5H", 150, 387, GIVEN_LEVEL, 0, 0x800C) + struct.pack("<HB", 550, TRADE) +
                  struct.pack("<HH", 553, 0) + struct.pack("<HH", 554, 2))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", INIT, lambda a, s: init.__setitem__(0, nds.frame))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    while init[0] is None:
        nds.run(1)
    fresh = seeded(SEED)
    ok, kept = True, 0
    for frame in READ_AT:
        nds.run(frame - (nds.frame - init[0]))
        lcg = nds.u32(LCG)
        table = list(struct.unpack(f"<{WORDS}I", nds.read(TABLE, 4 * WORDS)))
        kind, w = "other", fresh
        for twists in range(6):
            if table == w:
                kind = "seeded" if twists == 0 else f"twisted {twists} times"
                break
            w = twisted(w)
        chained = all(table[i] == (1812433253 * (table[i - 1] ^ (table[i - 1] >> 30)) + i) & 0xFFFFFFFF
                      for i in range(1, WORDS))
        found = "fresh" if chained and kind == "other" else kind
        kind += f" (as seeded from {table[0]:#x})" if chained else ""
        if frame == 500:
            if written is not None:
                nds.write(TABLE, struct.pack(f"<{WORDS}I", *written))
                table = written
            kept = temper(table[NEXT])
        if frame == 2900:
            print(f"  the twister's next output at 500: {kept:#x}")
            found = found if table == seeded(kept) else "not seeded from the next output"
        print(f"frame {frame}: main {lcg:#010x}, twister first word {table[0]:#010x}: {kind} from {SEED:#x}")
        ok = ok and found == READ_AT[frame]
    return ok


def main() -> int:
    if len(sys.argv) == 3:  # one case, in its own process (one Nds per process)
        written = twisted(seeded(CHOSEN)) if sys.argv[2] == "written" else None
        return 0 if trade(sys.argv[1], written) else 1
    ok = True
    for case, name in (("game", "the game's twister"), ("written", f"{CHOSEN:#x} written at 500")):
        print(name, flush=True)
        ok = subprocess.run([sys.executable, "-I", __file__, sys.argv[1], case]).returncode == 0 and ok
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
