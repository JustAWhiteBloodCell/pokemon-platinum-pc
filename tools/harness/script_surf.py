"""Command 192, Surf (script-commands/100-199.md, Command 192), from the house state of script_commands.py: as the
test-bed
script's 73 starts, the test-bed script after 73 is rewritten to 150 (Turtwig, script_gift.py), `190 411 0 108 890 1`
(Twinleaf, beside its pond, facing down at tile (108, 891), behaviour 0x10), `192 0`, a cry and 2. The player's record
(tile x and z at +0x58 and +0x60, facing at +0x28) and two words that turn 2 as the player mounts, RAM 0x0227F4C0 (in
the save's block) and 0x022A6454, are read after each frame. Down is then held from frame 300 to 340 and up from 380
to 440. Checked, frames counted from 192:
- the cut-in's cry (the given Pokémon's) at 75; the two words 0 to 2 at 125; the player on (108, 891) at 141; the
  script's cry at 143;
- surfing, each step down takes 8 frames, to (108, 895) at most within the hold;
- back up, each step takes 8 frames, the hop from (108, 891) to the bank (108, 890) 16, and both words go back to 0
  the frame after the player is on the bank.
About 20 s. usage: run.sh script_surf.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

STATE = (0x0227F4C0, 0x022A6454)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, events = [0], []
    patch = words(150, 387, 5, 0, 0x800D) + words(190, 411, 0, 108, 890, 1) + words(192, 0) + words(76, 25, 0, 2)

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 192): lambda a, n: events.append(("192", frame[0])),
             sc.CRY: lambda a, n: events.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    holds = {4: None, 300: "down", 340: None, 380: "up", 440: None}
    nds.hold("a")
    tiles, states, last = [], [], (None, None)
    for f in range(480):
        frame[0] = f
        if f in holds:
            nds.hold(*([holds[f]] if holds[f] else []))
        nds.run(1)
        tile = (nds.u32(sc.PLAYER_RECORD + 0x58), nds.u32(sc.PLAYER_RECORD + 0x60))
        state = tuple(nds.u32(w) for w in STATE)
        if tile != last[0]:
            tiles.append((f, tile))
        if state != last[1]:
            states.append((f, state))
        last = (tile, state)
    for a in hooks:
        nds.hook("exec", a, None)
    at = next(f for k, f, *r in events if k == "192")
    rel = lambda xs: [(f - at, v) for f, v in xs if f >= at]  # noqa: E731
    cries = [(f - at, *r) for k, f, *r in events if k == "cry"]
    want_tiles = [(141, (108, 891)), (226, (108, 892)), (234, (108, 893)), (242, (108, 894)), (250, (108, 895)),
                  (312, (108, 894)), (320, (108, 893)), (328, (108, 892)), (336, (108, 891)), (352, (108, 890))]
    checks = [("cries", cries == [(75, 387), (143, 25)], cries),
              ("state words", rel(states) == [(125, (2, 2)), (353, (0, 0))], rel(states)),
              ("tiles", rel(tiles) == want_tiles, rel(tiles))]
    for name, ok, got in checks:
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
    return 0 if all(ok for _, ok, _ in checks) else 1


if __name__ == "__main__":
    sys.exit(main())
