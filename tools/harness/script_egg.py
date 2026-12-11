"""Command 151, an egg given (script-commands/100-199.md, Command 151), from the house state of script_commands.py (no Pokémon in
the party), as script_gift.py: as the test-bed script's 73 starts, the field generator is pinned, the party's count
may be set and her script after 73 is rewritten to the case's commands, a cry and 2. Party entry 0 is decoded
(sections A-D as battle_turns.py does), and save block 0 outside the party is compared from the 73 to the cry.
Checked, each from a fresh load:
- `151 175 11` against `150 175 1 0` (the same species at level 1): the same personality, IVs, moves and level, 4
  draws each, the cry 3 frames after the command; the egg has bit 30 of the IV word set, friendship the species' egg
  cycles (personal byte 0x13) where the gift has its base friendship, B +0x1C 2011 and D +0x16 3002, D +0x10-0x12 the
  date and D +0x13-0x15 0, D +0x18, D +0x1C and D +0x1D 0, ball 4, a three-character name and 0xFFFF other than
  the gift's, over the species' name (the gift's characters after it); block 0 outside the party is as it was, where the gift's sets Pokédex bits;
- `151 447 10`: B +0x1C 2010 and D +0x16 2010;
- `40 0x8004 447` then `151 0x8004 11`: species 447 (a value);
- `151 175 11` with the count set to 6: the count stays 6, no draw, and the cry comes in the command's frame.
About 1 min. usage: run.sh script_egg.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds, lcg_draws  # noqa: E402
from script_commands import words  # noqa: E402

FIELD, SEED = 0x021BFB14, 0x12345678
SAVE, SPAN = 0x0227E1B0 - 0x14, 0xCF2C
PARTY_SPAN = (bt.PARTY - 4 - SAVE, bt.PARTY + 6 * bt.ENTRY - SAVE)
EGG_BIT = 1 << 30


def entry(n: Nds) -> dict:
    """Party entry 0: its personality value and sections A-D as u16 lists."""
    e = n.read(bt.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    halves = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
    order = bt.ORDERS[(pid >> 13 & 31) % 24]
    got = {"pid": pid}
    for name in "ABCD":
        got[name] = halves[16 * order.index(name):16 * order.index(name) + 16]
    got["level"] = bt.crypt(list(struct.unpack_from("<50H", e, 0x88)), pid)[2] & 0xFF
    return got


def ran(nds: Nds, commands: list, count: int | None = None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}
    op = commands[-3] if commands[0] == 40 else commands[0]

    def on73(addr, size):
        nds.w32(FIELD, SEED)
        if count is not None:
            nds.w32(bt.PARTY - 4, count)
        got["before"] = nds.read(SAVE, SPAN)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(*commands, 76, 0x800C, 0, 2))

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["draws"] = lcg_draws(SEED, nds.u32(FIELD))
            got["after"] = nds.read(SAVE, SPAN)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry, sc.handler(nds, op): lambda a, n: got.setdefault("cmd", frame[0])}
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
    got["count"] = nds.u32(bt.PARTY - 4)
    if got["count"] and count is None:
        got.update(entry(nds))
    lo, hi = PARTY_SPAN
    b, a = got.get("before", b""), got.get("after", b"")
    got["outside"] = [i for i in range(min(len(a), len(b))) if a[i] != b[i] and not lo <= i < hi]
    return got


def u32(words16: list, at: int) -> int:
    return words16[at] | words16[at + 1] << 16


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    gift = ran(nds, [150, 175, 1, 0, 0x800C])
    egg = ran(nds, [151, 175, 11])
    a, b, c, d = egg["A"], egg["B"], egg["C"], egg["D"]
    same = (egg["pid"] == gift["pid"] and u32(b, 8) & ~EGG_BIT == u32(gift["B"], 8) and b[:4] == gift["B"][:4]
            and egg["level"] == gift["level"] == 1 and egg["draws"] == gift["draws"] == 4)
    check("built as 150's", same and egg["cry"] == egg["cmd"] + 3, {k: egg.get(k) for k in ("pid", "draws", "cmd", "cry")})
    check("an egg", u32(b, 8) & EGG_BIT and a[6] & 0xFF != gift["A"][6] & 0xFF and a[0] == 175,
          {"ivs": hex(u32(b, 8)), "friendship": a[6] & 0xFF, "gift's": gift["A"][6] & 0xFF})
    g = gift["D"]
    dated = ((d[8] & 0xFF, d[8] >> 8, d[9] & 0xFF) == (g[9] >> 8, g[10] & 0xFF, g[10] >> 8)
             and d[9] >> 8 == 0 and d[10] == 0)
    check("places and dates", b[14] == 2011 and b[15] == 0 and d[11] == 3002 and d[12] == 0 and dated
          and d[13] == 0x0400 and d[14] == 0, {"B": b[14:16], "D": [hex(w) for w in d[8:15]]})
    check("name", c[3] == 0xFFFF and 0xFFFF not in c[:3] and c[:3] != gift["C"][:3] and c[4:7] == gift["C"][4:7],
          [hex(w) for w in c[:7]])
    check("no Pokédex bit", egg["outside"] == [] and gift["outside"] != [], len(gift["outside"]))
    riolu = ran(nds, [151, 447, 10])
    check("place 10", riolu["B"][14] == 2010 and riolu["D"][11] == 2010, (riolu["B"][14], riolu["D"][11]))
    held = ran(nds, [40, 0x8004, 447, 151, 0x8004, 11])
    check("species a value", held.get("A", [0])[0] == 447 and held["count"] == 1, held.get("A", [0])[0])
    full = ran(nds, [151, 175, 11], count=6)
    check("party full", full["count"] == 6 and full["draws"] == 0 and full["cry"] == full["cmd"],
          {k: full.get(k) for k in ("count", "draws", "cmd", "cry")})
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
