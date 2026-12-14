"""Command 617, a person's sprite shaken (script-commands/600-699.md, Command 617), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `617 P 8 90 3 0` (Snowpoint
Temple's one use, file 317) or `617 P 2 45 4 2`, then a cry and 2. Logged each frame: the draw offset routine
(0x020630AC; the record r0, the offset x, y and z at r1, fx32) and the person's tile (record + 0x58, + 0x60). Checked:
- the offset's x runs 0, 3, 0, -3 (in world units, x 4096) for 8 cycles of 4 frames, then 0; y and z stay 0;
- the routine's record is the test-bed person's (P 0 names her), and her tile does not move;
- a step every other frame from the frame after 617's, the last one also setting the offset back to 0;
- the cry comes in the last step's frame (the script waits for the shake);
- with 45 degrees a step, x follows the sine table's 4096ths times 4 (0, 2896 x 4, 4096 x 4, ...); z with 2.
The explainer named the routines. About 30 s. usage: run.sh script_person_shake.py ROM
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

OFFSET = 0x020630AC
HER_RECORD = 0x022A1B40
TILE_X, TILE_Z = 0x58, 0x60
FX = 4096
FRAMES = 80


def signed(v: int) -> int:
    return v - (1 << 32) if v & 0x80000000 else v


def ran(nds: Nds, ops: list[int]) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"offsets": [], "tiles": set()}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(617, *ops, 76, 0x8001, 0, 2))

    def on617(addr, size):
        got.setdefault("617", frame[0])

    def on_offset(addr, size):
        v = nds.register("r1")
        got["offsets"].append((frame[0], nds.register("r0"), [signed(nds.u32(v + 4 * i)) for i in range(3)]))

    def oncry(addr, size):
        got.setdefault("cry", frame[0])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 617): on617, OFFSET: on_offset, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        got["tiles"].add((nds.u32(HER_RECORD + TILE_X), nds.u32(HER_RECORD + TILE_Z)))
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    temple = ran(nds, [0, 8, 90, 3, 0])
    xs = [o[2][0] // FX if o[2][0] % FX == 0 else o[2][0] / FX for o in temple["offsets"]]
    check("617 0 8 90 3 0: x by frame", xs == [0, 3, 0, -3] * 8 + [0], xs)
    check("y and z stay 0", all(o[2][1] == 0 and o[2][2] == 0 for o in temple["offsets"]),
          {o[2][1] for o in temple["offsets"]} | {o[2][2] for o in temple["offsets"]})
    records = {o[1] for o in temple["offsets"]}
    check("her record, tile kept", records == {HER_RECORD} and len(temple["tiles"]) == 1,
          {"records": [hex(r) for r in records], "tiles": temple["tiles"]})
    frames = [o[0] for o in temple["offsets"]]
    steps = list(range(temple["617"] + 1, temple["617"] + 64, 2))
    check("a step every other frame from 617's next; the last also clears", frames == steps + steps[-1:],
          {"617": temple.get("617"), "frames": frames})
    check("the script goes on in the last step's frame", temple.get("cry") == steps[-1],
          {"617": temple.get("617"), "cry": temple.get("cry")})
    slow = ran(nds, [0, 2, 45, 4, 2])
    check("2 cycles of 45: the same", slow.get("cry") == slow["617"] + 31, {"617": slow.get("617"), "cry": slow.get("cry")})
    want = [round(math.sin(math.radians(45 * k)) * FX) * 4 for k in range(16)] + [0]
    got_x = [o[2][0] for o in slow["offsets"]]
    got_z = [o[2][2] for o in slow["offsets"]]
    check("617 0 2 45 4 2: x", got_x == want, [x / FX for x in got_x])
    check("z", got_z == [w // 2 for w in want], [z / FX for z in got_z])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
