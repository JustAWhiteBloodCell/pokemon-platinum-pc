"""Command 696, a record of a party member (script-commands/600-699.md, Command 696), from the house state of script_commands.py
(no Pokémon in the party), as script_story.py reads 566's: as the test-bed script's 73 starts, the field generator is
pinned (personality 0x84EA0B71, low byte 113) and her script after 73 is rewritten to `150 species 5 0 0x800C`, 0x8005
set to slot 0, the case's 696s on 0x8005, a cry and 2. Save section 27's group 2 (block 0 + 0x818C, four entries of
0x30 bytes) is read as the cry comes. Checked, each from a fresh load:
- for species 175 (male at 113), 396 (female) and 81 (no gender), entry 0 holds kind 10, count 0, the date as 566
  writes it, the species (u16 at +8), the gender 0, 1 or 2 (+0xA), the language 2 (+0xB), the game 12 (+0xC) and from
  +0xE the party entry's name with its 0xFFFF; entry 1 stays empty;
- a second 696 leaves the entries as one does;
- the cry comes in 696's frame.
About 1 min. usage: run.sh script_member_record.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FIELD, SEED = 0x021BFB14, 0x12345678
GROUP2, ENTRY, ENTRIES = 0x0227E1B0 + 0x818C, 0x30, 4
KIND, LANGUAGE, GAME = 10, 2, 12


def name(nds: Nds) -> list:
    """Party entry 0's name, to its 0xFFFF."""
    e = nds.read(bt.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    halves = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
    c = 16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("C")
    out = []
    for w in halves[c:c + 11]:
        out.append(w)
        if w == 0xFFFF:
            break
    return out


def ran(nds: Nds, species: int, times: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.w32(FIELD, SEED)
        script = words(150, species, 5, 0, 0x800C, 40, 0x8005, 0, *([696, 0x8005] * times), 76, 0x800C, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["group"] = nds.read(GROUP2, ENTRY * ENTRIES)
            got["name"] = name(nds)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry, sc.handler(nds, 696): lambda a, n: got.setdefault("696", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(12):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name_, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name_}: {got}", flush=True)

    once = {}
    for species, gender in [(175, 0), (396, 1), (81, 2)]:
        g = ran(nds, species, 1)
        e = g["group"][:ENTRY]
        named = list(struct.unpack_from(f"<{len(g['name'])}H", e, 0xE))
        ok = (e[0] == KIND and e[1] == 0 and struct.unpack_from("<H", e, 8)[0] == species and e[0xA] == gender
              and e[0xB] == LANGUAGE and e[0xC] == GAME and named == g["name"] and e[4:8] != bytes(4)
              and g["group"][ENTRY:2 * ENTRY] == bytes(ENTRY) and g["cry"] == g["696"])
        check(f"species {species}", ok, {"entry": e[:0xE].hex(" "), "name": len(g["name"]), "cry": g["cry"], "696": g["696"]})
        once[species] = g["group"]
    g = ran(nds, 175, 2)
    check("twice", g["group"] == once[175], g["group"][:0x10].hex(" "))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
