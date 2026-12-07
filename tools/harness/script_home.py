"""Home's white-out script (game-scripts.md, Home's white-out script), from the state `whiteout-home.dst` (made by
harness-rng's white-out runs: the player has lost, woken at home in zone 414 with respawn id 1, one Pokémon at 0 HP and
its first move at 33 of 35 PP, and pressed A; the next frame runs the script's first command). A is pressed for 2
frames every 20. Checked:
- the commands the script runs, in order, are those of script 0x7E4 as the engine reads it (tests/script_test.cpp);
- 79 lets the script go on 150 frames after 78;
- the party is as it was until 334, and healed (HP and PP) from its frame on.
About 2 min. usage: run.sh script_home.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_center as cc  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/whiteout-home.dst"
ORDER = [96, 94, 94, 95, 188, 189, 205, 44, 188, 189, 52, 78, 79, 334, 188, 189, 32, 29, 32, 29, 44, 27, 49, 52, 97, 2]


def main() -> int:
    if not STATE.exists():
        print(f"{STATE} is missing: it is made by the white-out runs (battle.md, Losing)")
        return 1
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    nds.load(str(STATE))
    handlers = {sc.handler(nds, c): c for c in set(ORDER)}
    check("each command has its own routine", len(handlers) == len(set(ORDER)), len(handlers))
    frame, ran, parties = [0], [], {}

    def on(command):
        def hit(addr, size):
            ran.append((frame[0], command))
            if command == 334:
                parties["before"] = cc.party(nds)
        return hit

    for a, c in handlers.items():
        nds.hook("exec", a, on(c))
    for f in range(2400):
        frame[0] = f
        nds.hold("a") if f % 20 < 2 else nds.hold()
        nds.run(1)
        if ran and ran[-1][1] == 2:
            break
    for a in handlers:
        nds.hook("exec", a, None)
    parties["after"] = cc.party(nds)
    print("    ", ran, flush=True)
    order = [c for _, c in ran]
    check("the commands of 0x7E4 in order", order == ORDER, order)
    first = {c: f for f, c in reversed(ran)}
    gap = first[334] - first[78] if {78, 334} <= first.keys() else None
    check("79 lets the script go on 150 frames after 78", gap == 150, gap)
    check("334 heals HP and PP", parties.get("before") == [(387, [33, 40, 0, 0], 0, 0, 23)]
          and parties["after"] == [(387, [35, 40, 0, 0], 0, 23, 23)], parties)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
