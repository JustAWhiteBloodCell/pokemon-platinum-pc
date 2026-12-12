"""Commands 637 and 639 (script-commands/600-699.md, Commands 637 and 639), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to the commands asked and a
cry. As the command starts, save section 34's u32 at + 4 (the trendy words learned) is set and the field generator's
state (0x021BFB14) pinned; at the cry the section, the generator, 0x800C and the strings put in message buffers
(script_partynames.py's PUT) are read; the cry is of 0x800C, so its argument is the answer. Checked, each from a
fresh load:
- the section is at block 0 + 0xCEB0, its + 0 and + 4 from this state 0x00000002 and 0;
- `637 0x800C 0` draws once from the field generator, takes the draw's high half modulo the clear bits' count, and
  sets the clear bit of that rank from bit 0 up: with + 4 at 0, 0xAAAAAAAA and 0xFFFF0000 for three seeds each, and
  with only bit 0 or bit 31 clear; 0x800C gets the bit, and buffer 0 bank 444's entry of that number;
- 637's buffer may come from a variable (0x8001 at 2: buffer 2);
- with every bit set, 637 gives 0xFFFF, draws nothing, sets nothing and puts nothing;
- `639 0x800C` gives 1 with every bit set and 0 with one clear, drawing nothing;
- each goes on in its own frame (the cry comes in the command's frame).
The explainer named the routines, the section and the bank. About 1 min. usage: run.sh script_trendy_words.py ROM
"""
import pathlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import check_text as ct  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
SECTION, FIELD_SEED, PUT, BANK = 34, 0x021BFB14, 0x0200B448, 444
SEEDS = (0x12345678, 0x0BADF00D, 0xCAFE1234)


def section_at(nds: Nds) -> int:
    return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * SECTION)


def ran(nds: Nds, asked: bytes, command: int, learned=None, seed=None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {"puts": []}, [0]

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, asked + words(76, 0x800C, 0, 2))

    def oncommand(a, n):
        if "at" in got:
            return
        got["at"] = frame[0]
        got["before"] = struct.unpack("<II", nds.read(section_at(nds), 8))
        if learned is not None:
            nds.write(section_at(nds) + 4, struct.pack("<I", learned))
        if seed is not None:
            nds.write(FIELD_SEED, struct.pack("<I", seed))
        nds.hook("exec", PUT, put)

    def put(a, n):
        s = nds.register("r2")
        k = nds.u16(s + 2)
        got["puts"].append((nds.register("r1"), list(struct.unpack(f"<{k}H", nds.read(s + 8, 2 * k)))))

    def oncry(a, n):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["section"] = struct.unpack("<II", nds.read(section_at(nds), 8))
            got["seed"] = nds.u32(FIELD_SEED)
            got["answer"] = nds.register("r0") & 0xFFFF

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): oncommand, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in list(hooks) + [PUT]:
        nds.hook("exec", a, None)
    got["at"] = got.get("cry", -1) - got.get("at", -2)
    return got


def drawn(seed: int) -> tuple[int, int]:
    nxt = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
    return nxt, nxt >> 16


def main() -> int:
    rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    bank = ct.read_bank(Narc(rom.file(ids["msgdata/pl_msg.narc"])).member(BANK))[1]
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def entry(i):
        return bank[i][:bank[i].index(0xFFFF)]

    g = ran(nds, words(639, 0x800C), 639)
    nds.load(str(sc.HOUSE))
    check("section 34 at block 0 + 0xCEB0, 2 and 0", section_at(nds) == SAVE + 0x14 + 0xCEB0 and
          g["before"] == (2, 0), (hex(section_at(nds)), g["before"]))
    wrong = []
    for learned in (0, 0xAAAAAAAA, 0xFFFF0000, 0xFFFFFFFE, 0x7FFFFFFF):
        for seed in SEEDS:
            g = ran(nds, words(637, 0x800C, 0), 637, learned, seed)
            nxt, r = drawn(seed)
            clear = [b for b in range(32) if not learned >> b & 1]
            i = clear[r % len(clear)]
            ok = (g["answer"] == i and g["section"] == (2, learned | 1 << i) and g["seed"] == nxt and
                  g["puts"] == [(0, entry(i))] and g["at"] == 0)
            if not ok:
                wrong.append((hex(learned), hex(seed), i, g))
    check("637 sets the clear bit of the draw's rank", wrong == [], wrong)
    g = ran(nds, words(40, 0x8001, 2, 637, 0x800C, 0x8001), 637, 0, SEEDS[0])
    check("637's buffer from a variable", [p[0] for p in g["puts"]] == [2], g["puts"])
    g = ran(nds, words(637, 0x800C, 0), 637, 0xFFFFFFFF, SEEDS[0])
    check("637 with every bit set", (g["answer"], g["section"], g["seed"], g["puts"]) ==
          (0xFFFF, (2, 0xFFFFFFFF), SEEDS[0], []), g)
    got = [(lambda r: (r["answer"], r["seed"], r["at"]))(ran(nds, words(639, 0x800C), 639, v, SEEDS[0]))
           for v in (0xFFFFFFFF, 0xFFFFFFFE)]
    check("639: 1 with every bit set, else 0", got == [(1, SEEDS[0], 0), (0, SEEDS[0], 0)], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
