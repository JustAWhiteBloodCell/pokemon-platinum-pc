"""Commands 531 and 584, a party member found by nature and a member's types (script-commands/500-599.md, Commands
531 and 584), from the house state of script_commands.py: as the test-bed script's 73 starts, the field generator is
pinned, and the script after 73 rewritten to gifts (150) of a Turtwig (387) and a Combee (415), `531 0x8000 V`,
`584 0x8001 0x8002 slot` and a cry of one of 0x8000, 0x8001 and 0x8002 (the cry's value is read
as it starts; one run per variable). Checked: 531 gives the first slot whose personality
mod 25 is V and 0xFF when none is; 584 gives the member's two types, Grass twice (12) for the Turtwig and Bug (6) and
Flying (2) for the Combee.
usage: run.sh script_nature_types.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIVE, FIND_NATURE, TYPES, CRY = 150, 531, 584, 76
TURTWIG, COMBEE = 387, 415
NATURES, NONE = 25, 0xFF
GRASS, BUG, FLYING = 12, 6, 2
SEED = 7


def personality(nds: Nds, slot: int) -> int:
    return struct.unpack_from("<I", nds.read(bt.PARTY + bt.ENTRY * slot, 4))[0]


def ran(nds: Nds, nature: int, slot: int, var: int = 0x8000) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"cries": []}

    def on73(addr, size):
        nds.pin_rng(SEED)
        patch = (words(GIVE, TURTWIG, 5, 0, 0x800C) + words(GIVE, COMBEE, 5, 0, 0x800C)
                 + words(FIND_NATURE, 0x8000, nature) + words(TYPES, 0x8001, 0x8002, slot)
                 + words(CRY, var, 0, 2))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def oncry(addr, size):
        got["cries"].append(nds.register("r0"))
        if "natures" not in got:
            got["natures"] = [personality(nds, n) % NATURES for n in range(2)]

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got["cries"][0], got.get("natures", [])


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False
    _, natures = ran(nds, 0, 0)
    absent = next(n for n in range(NATURES) if n not in natures)
    types = {0: (GRASS, GRASS), 1: (BUG, FLYING)}
    for nature, slot in [(natures[1], 1), (natures[0], 0), (absent, 1)]:
        cries = [ran(nds, nature, slot, var)[0] for var in (0x8000, 0x8001, 0x8002)]
        want = [natures.index(nature) if nature in natures else NONE, *types[slot]]
        ok = cries == want
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: natures {natures}, 531 {nature} and 584 slot {slot} gave {cries}, "
              f"want {want}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
