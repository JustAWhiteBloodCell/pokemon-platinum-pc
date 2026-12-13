"""Commands 548 and 549, a move taught on the move-learning screen (script-commands/500-599.md, Commands 548 and 549),
from the house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to
give a level-5 Turtwig (150), `548 slot 14`, `549 0x8001`, a cry of 0x8001 and 2. The keys go to the screen every 24
frames, and the member's moves, PP and PP Ups are read from its party entry after the cry. Checked, each from a fresh
load:
- A each time (the move, YES, the messages): Swords Dance goes into the first empty slot, 2, with its 30 PP and no
  PP Ups, the other moves kept; 549 gives 0;
- nothing for two turns (the screen fading in), B (Cancel), then A (YES to stopping): the moves stay as they were; 549 gives 0xFF.
The explainer named the routines. About 1 min. usage: run.sh script_teach_move.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
PARTY_COUNT, PARTY, ENTRY = 0x9C, 0xA0, 0xEC
ORDERS = ["ABCD", "ABDC", "ACBD", "ACDB", "ADBC", "ADCB", "BACD", "BADC", "BCAD", "BCDA", "BDAC", "BDCA",
          "CABD", "CADB", "CBAD", "CBDA", "CDAB", "CDBA", "DABC", "DACB", "DBAC", "DBCA", "DCAB", "DCBA"]
TURTWIG, SWORDS_DANCE, TACKLE, WITHDRAW = 387, 14, 33, 110
KEY_GAP, FRAMES = 24, 1400


def crypt(ws, seed):
    out = []
    for w in ws:
        seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
        out.append(w ^ (seed >> 16))
    return out


def moves(nds: Nds, slot: int) -> tuple:
    """The entry's moves, PP and PP Ups, from its section B (saves.md, Party entry)."""
    e = BLOCK0 + PARTY + ENTRY * slot
    pid, _, check = struct.unpack("<IHH", nds.read(e, 8))
    sections = crypt(list(struct.unpack("<64H", nds.read(e + 8, 128))), check)
    at = 16 * ORDERS[(pid >> 13 & 31) % 24].index("B")
    raw = struct.pack("<16H", *sections[at:at + 16])
    return list(struct.unpack_from("<4H", raw, 0)), list(raw[8:12]), list(raw[12:16])


def ran(nds: Nds, keys: list) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        if "slot" in got:
            return
        got["slot"] = nds.u32(BLOCK0 + PARTY_COUNT)
        script = words(150, TURTWIG, 5, 0, 0x800C) + words(548, got["slot"], SWORDS_DANCE) + words(549, 0x8001)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script + words(76, 0x8001, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", nds.register("r0")),
             sc.handler(nds, 548): lambda a, n: got.setdefault("548", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    pressed = 0
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        if "548" in got and f > got["548"] and (f - got["548"]) % KEY_GAP == 0:
            key = keys[min(pressed, len(keys) - 1)]
            nds.hold(*([key] if key else []))
            pressed += 1
        elif "548" in got and (f - got["548"]) % KEY_GAP == 2:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    if "cry" in got:
        got["moves"] = moves(nds, got["slot"])
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for name, keys, want, answer in (
            ("learnt", ["a"], ([TACKLE, WITHDRAW, SWORDS_DANCE, 0], [35, 40, 30, 0], [0, 0, 0, 0]), 0),
            ("stopped", [None, None, "b", "a"], ([TACKLE, WITHDRAW, 0, 0], [35, 40, 0, 0], [0, 0, 0, 0]), 0xFF)):
        g = ran(nds, keys)
        ok = g.get("cry") == answer and g.get("moves") == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: 549 {g.get('cry')}, moves {g.get('moves')}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
