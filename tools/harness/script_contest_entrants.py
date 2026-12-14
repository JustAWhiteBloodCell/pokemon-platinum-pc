"""250's contest set-up and the reads before the stage (script-commands/200-299.md, The Contest Hall), from the house
state of script_commands.py. The test-bed script's 73 is rewritten to `250 R C M 0`, `266 E V` for E = 0-3, 265, 268,
272, 249, 256 and 251, then a cry. The three computer entrants are predicted from contest_data.narc member 0 (0x30
bytes a record: the look at +0x08, the flags at +0x20) by the picker's rule. 250 reseeds the field generator
(0x021BFB14) to (S × (word + 10)) & 0xFFFF, S the clock's seconds of the day, then draws twice (the stage set and the
judge), then for each entrant k = 1-3 r % n over the candidates left, r the generator's high half. Checked for
several contests, and with the generator's word poked before 250:
- one S fits every reseed, and 250 draws 17 times in all;
- 266 E gives the look of record k = 3 - E: the player's (0xBA or 0xBB) for E = 3, the predicted records' for 0-2;
- 265 gives 3; 268 gives 0, or 2 for practice; 272 gives the rank, category, mode and slot;
- the generator after 251 is what it was before 250;
- 249 holds the script 2 frames (3 once, with lag) and 256 4;
- 47 shows message 0 and waits for A, as 44 does: the script goes on after A.
usage: run.sh script_contest_entrants.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from script_commands import words  # noqa: E402

LCRNG = 0x021BFB14
DRAW = 0x0201D2E8  # the field generator's draw
DAY = 86400
RECORD = 0x30
LOOKS, SETTINGS, PLAYER_ENTRANT, KIND = 0x40E0, 0x40E6, 0x40E4, 0x40E5
PRACTICE_MODES = {3, 5, 7}
FAME_FLAG = 0x964


def records(rom_path: str) -> list[tuple[int, int]]:
    rom = Rom(Path(rom_path).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    data = Narc(rom.file(ids["contest/data/contest_data.narc"])).member(0)
    return [(struct.unpack_from("<H", data, i + 8)[0], struct.unpack_from("<H", data, i + 0x20)[0])
            for i in range(0, len(data) - RECORD + 1, RECORD)]


def passes(flags: int, rank: int, category: int, mode: int, late: bool) -> bool:
    kind = flags >> 10 & 3
    if flags & 7 != rank or not flags >> (3 + category) & 1:
        return False
    if mode in PRACTICE_MODES:
        if not flags >> 9 & 1:
            return False
    elif mode in (4, 6, 8):
        if not flags >> 8 & 1:
            return False
    elif flags >> 8 & 3:
        return False
    return kind != 1 if late else kind not in (2, 3)


def predicted(table, seed: int, rank: int, category: int, mode: int, late: bool) -> list[int]:
    def draw() -> int:
        nonlocal seed
        seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        return seed >> 16
    draw()  # the stage set
    draw()  # the judge
    left = [r for r in table if passes(r[1], rank, category, mode, late)]
    kept = [r for r in left if r[1] >> 10 & 3 == 3]
    aside = kept[draw() % len(kept)] if kept else None
    picked = []
    while len(picked) < 3:
        r = left[draw() % len(left)]
        if r[1] >> 10 & 3 == 3:
            continue
        picked.append(r)
        left.remove(r)
    if aside:
        picked[draw() % 3] = aside
    return [r[0] for r in picked]  # k = 1, 2, 3


def ran(nds: Nds, rank: int, category: int, mode: int, poke=None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = words(250, rank, category, mode, 0)
    for e in range(4):
        patch += words(266, e, LOOKS + e)
    patch += words(265, PLAYER_ENTRANT, 268, KIND, 272, SETTINGS, SETTINGS + 1, SETTINGS + 2, SETTINGS + 3)
    patch += words(249, 3, 256, 47) + bytes([0]) + words(251, 0, 76, 0x8004, 0, 2)
    frame, log = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def on250(addr, size):
        if poke is not None:
            nds.write(LCRNG, poke.to_bytes(4, "little"))
        log["seed"] = nds.u32(LCRNG)
        log["draws"] = []

    def on_draw(addr, size):
        if "draws" in log and 249 not in log:
            log["draws"].append(nds.u32(LCRNG))

    hooks = {sc.handler(nds, 73): on73,
             sc.handler(nds, 250): on250,
             DRAW: on_draw,
             sc.handler(nds, 47): lambda a, n: log.setdefault(47, frame[0]),
             sc.handler(nds, 249): lambda a, n: log.setdefault(249, frame[0]),
             sc.handler(nds, 256): lambda a, n: log.setdefault(256, frame[0]),
             sc.handler(nds, 251): lambda a, n: log.setdefault(251, frame[0]),
             sc.CRY: lambda a, n: log.setdefault("after", nds.u32(LCRNG))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(900):
        frame[0] = f
        if f == 4:
            nds.hold()
        if 47 in log and f > log[47] + 20:
            if (f - log[47]) % 64 < 60:
                nds.hold("a")
            else:
                nds.hold()
        nds.run(1)
        if "after" in log:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    a, bit = sc.flag(FAME_FLAG)
    log["late"] = bool(nds.u8(a) & bit)
    log["looks"] = [nds.u16(sc.variable(LOOKS + e)) for e in range(4)]
    log["vars"] = [nds.u16(sc.variable(v)) for v in (PLAYER_ENTRANT, KIND, *range(SETTINGS, SETTINGS + 4))]
    return log


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    table = records(sys.argv[1])
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}", flush=True)

    days = set(range(DAY))
    for rank, category, mode, poke in ((0, 0, 0, None), (0, 3, 0, None), (1, 2, 0, None), (3, 4, 0, None),
                                       (0, 1, 3, None), (0, 0, 0, 0x12345678), (2, 1, 0, 0xDEADBEEF)):
        log = ran(nds, rank, category, mode, poke)
        if "after" not in log:
            check(False, f"{rank} {category} {mode}: the cry never came")
            continue
        # National dex not checked here: the house state has none, so kinds 2 and 3 are dropped unless the flag says.
        reseed = log["draws"][0] if log["draws"] else None
        days &= {s for s in days if (s * (log["seed"] + 10)) & 0xFFFF == reseed}
        check(bool(days) and len(log["draws"]) == 17,
              f"{log['seed']:#x} reseeded to {reseed:#x}, {len(days)} S fit so far, {len(log['draws'])} draws")
        guess = predicted(table, reseed or 0, rank, category, mode, False)
        looks = log["looks"]
        check(looks[:3] == guess[::-1] and looks[3] in (0xBA, 0xBB, 0, 0x61),
              f"{rank} {category} {mode}: 266 gave {[hex(v) for v in looks]}, predicted {[hex(v) for v in guess[::-1]]}")
        want_kind = 2 if mode in PRACTICE_MODES else 0
        check(log["vars"] == [3, want_kind, rank, category, mode, 0], f"265, 268, 272 gave {log['vars']}")
        check(log["after"] == log["seed"], f"the generator {log['seed']:#x} before 250, {log['after']:#x} after 251")
        check(log[256] - log[249] in (2, 3) and log[47] - log[256] == 4 and log[251] > log[47] + 20,
              f"249 at {log[249]}, 256 at {log[256]}, 47 at {log[47]}, 251 at {log[251]} after A")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
