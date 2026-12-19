"""Command 477 case 56 and command 478, the Battle Tower's partner candidates (script-commands/400-499.md, Commands 477
and 478), from the house state of script_commands.py: as 73 starts, the points record's day seed is set and the
test-bed script is replaced by `475 0 2`, `477 57`, `477 56` and `478 X Y 0x8000 0x8001` for each partner X and
member Y. As 477 first starts, W + 0x2E and + 0x36 get the player's team's species and items. Predicted (the
explainer's reading, tower-work-cases.txt): 56 builds trainers 300-304 into entries 2-6 (W + 0x78 + 0x110 k) in turn,
each team as 132 0x28 builds a foe's (frontier_tower_team.py's prediction) with the generator going on, and a set of
the player's species drawing again and the player's items counting as taken; 478 X Y gives member Y of entry 2 + X:
its species (low 11 bits) and first move (+ 4: the explainer named it the item; the harness showed the move). The
entry's + 0x18 is 0xFFFF and + 0x1A three times the trainer, the intro 510 prints.
About 1 min. usage: run.sh script_tower_partners.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import frontier_tower_team as ft  # noqa: E402
import script_commands as sc  # noqa: E402
import script_tower_set as ts  # noqa: E402
import script_tower_work as tw  # noqa: E402
from ndsfs import Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PARTNERS, FIRST_PARTNER, SIZE = 5, 300, 2
OUT = 0x4050  # 478's answers from here, two a member


def predicted(data: ft.Data, trainer: int, count: int, x: int, species: list, items: list) -> tuple[list, int]:
    """frontier_tower_team.py's prediction, with the player's species and items taken from the start."""
    def draw() -> int:
        nonlocal x
        x = ts.step(x)
        return (x // 0xFFFF) & 0xFFFF

    _, sets = data.trainers[trainer]
    picked, taken_species, taken_items, tries = [], list(species), list(items), 0
    while len(picked) < count:
        s = sets[draw() % len(sets)]
        m = data.sets[s]
        sp, item = struct.unpack_from("<H", m, 0)[0], struct.unpack_from("<H", m, 0xC)[0]
        if sp in taken_species:
            continue
        if tries < ft.ITEM_TRIES and item != 0 and item in taken_items:
            tries += 1
            continue
        picked.append(s)
        taken_species.append(sp)
        taken_items.append(item)
    lo = draw()
    ot = lo | draw() << 16
    out = []
    for slot, s in enumerate(picked):
        m = data.sets[s]
        while True:
            lo = draw()
            pid = lo | draw() << 16
            if pid % 25 == m[0xB] and not ft.shiny(ot, pid):
                break
        item = ft.REPLACED[slot] if tries >= ft.ITEM_TRIES else struct.unpack_from("<H", m, 0xC)[0]
        out.append({"species": struct.unpack_from("<H", m, 0)[0], "item": item, "pid": pid, "ot": ot,
                    "move": struct.unpack_from("<H", m, 2)[0]})
    return out, x


def ran(nds: Nds, seed: int, species: list, items: list) -> dict:
    got = {}
    asks = b"".join(words(478, x, y, OUT + 2 * (SIZE * x + y), OUT + 2 * (SIZE * x + y) + 1)
                    for x in range(PARTNERS) for y in range(SIZE))
    patch = words(tw.MAKE, 0, 2, tw.TOWER, ts.SEED, 0, 0x8004, tw.TOWER, 56, 0, 0x8004) + asks

    def on73(addr, size):
        if "fs" in got:
            return
        got["fs"] = nds.u32(nds.register("r0") + tw.FIELD_SYSTEM)
        rec = tw.section(nds, 23) + ts.POINTS
        nds.write(rec + 4, seed.to_bytes(4, "little"))
        nds.write(rec + 8, (nds.u16(rec + 8) & ~(1 << 10)).to_bytes(2, "little"))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2))

    def on477(addr, size):
        if "w" in got:
            return
        w = nds.u32(got["fs"] + tw.WORK)
        got["w"] = w
        nds.write(w + 0x2E, struct.pack("<4H", *(species + [0] * (4 - len(species)))))
        nds.write(w + 0x36, struct.pack("<4H", *(items + [0] * (4 - len(items)))))

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, tw.TOWER): on477}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(120):
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    w = got["w"]
    entries = []
    for k in range(PARTNERS):
        e = w + ft.ENTRY + ft.ENTRY_BYTES * (2 + k)
        at = [e + ft.MONS + ft.MON_BYTES * j for j in range(SIZE)]
        mons = [{"species": nds.u16(a) & 0x7FF, "item": nds.u16(a + 2), "pid": nds.u32(a + 0x10),
                 "ot": nds.u32(a + 0xC)} for a in at]
        entries.append({"trainer": nds.u16(e), "mons": mons, "intro": (nds.u16(e + 0x18), nds.u16(e + 0x1A)),
                        "result": nds.u8(w + 0x838 + k)})
    return {"entries": entries, "random": nds.u32(w + 8), "before": got.get("random"),
            "asks": [nds.u16(sc.variable(OUT + i)) for i in range(2 * SIZE * PARTNERS)]}


def main() -> int:
    data = ft.Data(Rom(Path(sys.argv[1]).read_bytes()))
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    first = data.sets[data.trainers[FIRST_PARTNER][1][0]]
    avoid_species = [struct.unpack_from("<H", first, 0)[0], 0]
    avoid_items = [struct.unpack_from("<H", first, 0xC)[0], 0]
    for seed, species, items in ((0x12345678, [0, 0], [0, 0]), (0x0BADF00D, avoid_species, avoid_items)):
        _, start, _ = ts.predicted(seed, False, 0)
        got = ran(nds, seed, species, items)
        x = start
        name = f"S {seed:#x}, player {species} {items}"
        for k, e in enumerate(got["entries"]):
            want, x = predicted(data, FIRST_PARTNER + k, SIZE, x, species, items)
            print(name, k, "intro", e["intro"], "result", e["result"])
            check(f"{name}: partner {k}'s trainer", e["trainer"], FIRST_PARTNER + k)
            check(f"{name}: partner {k}'s team", e["mons"],
                  [{k2: v for k2, v in m.items() if k2 != "move"} for m in want])
            check(f"{name}: partner {k}'s intro (+ 0x18, + 0x1A)", e["intro"], (0xFFFF, 3 * (FIRST_PARTNER + k)))
            check(f"{name}: 478 {k} 0/1", got["asks"][4 * k:4 * k + 4],
                  [want[0]["species"], want[0]["move"], want[1]["species"], want[1]["move"]])
        check(f"{name}: the generator after", got["random"], x)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
