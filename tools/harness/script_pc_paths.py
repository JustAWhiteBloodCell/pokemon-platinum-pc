"""The PC's script 2018 down each of its paths (pc-commands in script-commands/100-199.md and 400-499.md): from the
house state of script_commands.py as in field_pc.py, warped to zone 6 below the PC at (12, 3) facing up, then A, and
the keys of each run below, 150 frames apart (300 for a wait). Hooks log, with the frame, the handlers of the commands in WATCHED and
the script's comparisons (r0, r1) after the first of 436, 683 and 822, which give the value the branch reads.
- storage: box storage, deposit (171 0), B until the app closes: expect 161, then 779, 205, 43 and the list again.
- own: the player's PC, the mailbox (436, then 44 0x34 with none), then the Ball Capsules (683, then 44 0x76).
- fame: flag 0x964 set as 587 runs; the Hall of Fame entry (822, then 44 0x83 with no record).
About 1 min. usage: run.sh script_pc_paths.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PLACE = (6, 0, 12, 4, 0)
WATCHED = (44, 52, 67, 68, 161, 169, 171, 177, 188, 205, 435, 436, 587, 683, 779, 822, 97)
COUNTED = (436, 683, 822)
CLEARED = 0x964
GAP, WAIT = 150, 300
# A starts the script and each A after it closes a message or picks; "wait" lets 300 frames pass; "a@N" presses A
# every GAP frames until command N runs (at most TRIES times), then waits 30 frames.
RUNS = {
    "storage": ["a", "a@67", "a", "a@68", "a", "wait", "wait", "b", "wait", "b", "wait", "a", "wait", "b@161",
                "wait", "b@67", "b"],
    "own": ["a", "a@67", "down", "a", "a@68", "a", "a@68", "down", "a", "a@68", "b@67", "b"],
    "fame": ["a", "a@67", "down", "down", "down", "a", "a@67", "b"],
}
TRIES = 12


def ran(nds: Nds, name: str, keys: list[str]) -> None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    rewritten, log, counting = [], [], []

    def on73(addr, size):
        if not rewritten:
            rewritten.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, *PLACE) + words(2))

    def watch(command):
        def hook(addr, size):
            if rewritten:
                log.append((nds.frame, command))
                if command == 587 and name == "fame":
                    sc.set_flag(CLEARED)(nds)
                if command in COUNTED:
                    counting.append(command)
        return hook

    def on_compare(addr, size):
        if counting:
            log.append((nds.frame, f"compare {nds.register('r0')} {nds.register('r1')}"))
            counting.clear()

    hooks = {sc.handler(nds, 73): on73, sc.COMPARE: on_compare} | {sc.handler(nds, c): watch(c) for c in WATCHED}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold()
    nds.run(300)
    def press(key, frames=GAP):
        nds.hold(key)
        nds.run(4)
        nds.hold()
        nds.run(frames)

    for key in keys:
        if key == "wait":
            nds.run(WAIT)
        elif "@" in key:
            key, until = key.split("@")
            seen = len(log)
            for _ in range(TRIES):
                if any(w == int(until) for _, w in log[seen:]):
                    break
                press(key)
            nds.run(30)
        else:
            press(key, 30 if key in ("up", "down") else GAP)
    for a in hooks:
        nds.hook("exec", a, None)
    print(f"{name}: " + ", ".join(f"{f}:{w}" for f, w in log), flush=True)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    for name, keys in RUNS.items():
        ran(nds, name, keys)
    return 0


if __name__ == "__main__":
    sys.exit(main())
