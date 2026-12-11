"""Command 150, a Pokémon given (script-commands/100-199.md, Command 150), from the house state of script_commands.py
(no Pokémon
in the party): as the test-bed script's 73 starts, the party's count (the word before the party, PARTY - 4) may be set and her
script after 73 is rewritten to `150 species level item 0x800C`, a cry of 0x800C and 2, so the cry shows the result.
The party's count and entry 0's species (section A, decrypted as battle_turns.py does) are read after the cry, and
the field generator (FIELD, the explainer's pointer; battle.md) is pinned as the 73 starts and read as the cry comes.
Checked, each from a fresh load:
- `150 387 5 0`: the cry (the next command) comes 3 frames after 150 and gives 1, the count is 1 and entry 0 is
  species 387; the field generator stepped 4 times (the PID's two halves and two IV words);
- `150 390 5 0` with the count set to 6 first: the cry comes 3 frames after 150 and gives 0, and the count stays 6.
About 30 s. usage: run.sh script_gift.py ROM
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


def species(n: Nds) -> int:
    entry = n.read(bt.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", entry)
    sections = bt.crypt(list(struct.unpack_from("<64H", entry, 8)), check)
    return sections[16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("A")]


def ran(nds: Nds, kind: int, count: int | None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        if count is not None:
            nds.w32(bt.PARTY - 4, count)
        nds.w32(FIELD, SEED)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(150, kind, 5, 0, 0x800C, 76, 0x800C, 0, 2))

    def oncry(addr, size):
        got.setdefault("cry", (frame[0], nds.register("r0")))
        got["draws"] = lcg_draws(SEED, nds.u32(FIELD))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry, sc.handler(nds, 150): lambda a, n: got.setdefault("150", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(10):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    got["count"] = nds.u32(bt.PARTY - 4)
    if got["count"] and count is None:
        got["species"] = species(nds)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    g = ran(nds, 387, None)
    check("given", g.get("cry") == (g.get("150", 0) + 3, 1) and g["count"] == 1 and g.get("species") == 387
          and g.get("draws") == 4, g)
    g = ran(nds, 390, 6)
    check("party full", g.get("cry") == (g.get("150", 0) + 3, 0) and g["count"] == 6, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
