"""Command 293, the rival's battle, and 236 after it (script-commands/200-299.md, Command 293), from make_states' battle-jit.dst:
the opening's battle on Route 201 (zone 342), the player's Turtwig against trainer 851's Chimchar, which Route 201's
script 12 started with 293. One side's HP is written to 1 and A is pressed for 6 frames in every 30. The handlers of
the commands that follow (236, 161, 98, 188, 334, 190) and the battle's result test RESULT (r0 is the result) are
watched, with the zone. Checked, each from a fresh load:
- the player at 1 HP: the result is 2 (lost), 236 runs in that frame and the script goes on: 161 two frames later
  (it starts the map, 69 frames), then 98, the script's fades, 334 and its 190 home (zone 414); the zone stays 342
  until that 190, so the game's white-out does not run;
- the rival at 1 HP: the result is 1 (won) and 236 runs 83 frames later (293 starts the map again and fades in
  first); no 161 runs; then 98, 334 and the 190 home.
About 3 min. usage: run.sh script_rivalbattle.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

RESULT, ZONE = 0x02052868, 0x0227F430


def ran(n: Nds, lose: bool) -> list[tuple]:
    n.load(bt.STATES / "battle-jit.dst")
    if lose:
        bt.set_hp(n, 1, n.u16(bt.BATTLERS + bt.MAX_HP))
    else:
        n.write(bt.BATTLERS + bt.BATTLER_SIZE + bt.HP, bt.u16(1))
    frame, log = [0], []
    hooks = {sc.handler(n, c): (lambda c: lambda a, s: log.append((c, frame[0], n.u16(ZONE))))(c)
             for c in (236, 161, 98, 188, 334, 190)}
    hooks[RESULT] = lambda a, s: log.append(("result", frame[0], n.register("r0")))
    for a, f in hooks.items():
        n.hook("exec", a, f)
    for f in range(6000):
        frame[0] = f
        n.hold("a") if f % 30 < 6 else n.hold()
        n.run(1)
        if any(e[0] == 190 for e in log):
            break
    n.hold()
    for a in hooks:
        n.hook("exec", a, None)
    return log


def at(log: list[tuple], what) -> tuple | None:
    return next((e for e in log if e[0] == what), None)


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    log = ran(n, lose=True)
    result, after, restart, home = at(log, "result"), at(log, 236), at(log, 161), at(log, 190)
    check("lost: 2, 236 at once, then 161, no white-out",
          result is not None and result[2] == 2 and after and after[1] == result[1] and restart
          and restart[1] == after[1] + 2 and home
          and all(e[2] == 342 for e in log if e[0] != "result" and e[1] <= home[1]), log)
    log = ran(n, lose=False)
    result, after = at(log, "result"), at(log, 236)
    check("won: 1, 236 83 frames on, no 161",
          result is not None and result[2] == 1 and after and after[1] == result[1] + 83 and at(log, 161) is None
          and at(log, 190) is not None, log)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
