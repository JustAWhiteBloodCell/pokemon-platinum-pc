"""Commands 439 and 440, a random number below N into a variable, and 45, a message by a value
(script-commands/400-499.md,
Commands 439 and 45, Command 440), from the house state of script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to
the case's commands and a cry of 0x8004. Checked, each from a fresh load:
- 439 0x8004 n with the field generator (0x021BFB14) pinned to S as 439 starts: the generator ends at S advanced once
  and the cry's argument is its high half % n, for n 10, 7, 1 and n 10 through a variable; the cry comes one frame
  after 439's;
- 440 the same: n 10, 7, 100 and 0xFFFF, and 100 through a variable;
- 45 0x8004 with 0x8004 at 0x0105 asks the text routine (0x021DD444) for message 5, as 44 5 does, and the top
  screen 120 frames on is the same as 44 5's.
About 3 min. usage: run.sh script_random.py ROM
"""
import hashlib
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import RNG_LCG, ROOT, Nds, lcg_next  # noqa: E402
from script_commands import words  # noqa: E402

SEED = 0x1234ABCD


def ran(nds: Nds, patch: bytes, command: int, press=False) -> tuple:
    """The cry's argument, the generator's state at the cry, the text routine's message numbers, and the frames from
    `command` to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, texts, state = [0], [], [], []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x8004, 0x77) + patch + words(76, 0x8004, 0, 2))

    def started(addr, size):
        log.append(("cmd", frame[0]))
        if command in (439, 440):
            nds.pin_rng(SEED)

    def cried(addr, size):
        log.append(("cry", frame[0], nds.register("r0")))
        state.append(nds.u32(RNG_LCG))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): started, sc.CRY: cried,
             sc.TEXT: lambda a, n: texts.append(nds.register("r2"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        if press and f > 4:
            nds.hold(*(("a",) if f % 30 == 0 else ()))
        nds.run(1)
        if state:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "cmd"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    if not cry or start is None:
        return None, None, texts, None
    return cry[2], state[0], texts, cry[1] - start


def shown(nds: Nds, patch: bytes) -> tuple:
    """The text routine's message numbers after `patch`, and a hash of the top screen 120 frames after 73."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    texts = []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2))

    hooks = {sc.handler(nds, 73): on73, sc.TEXT: lambda a, n: texts.append(nds.register("r2"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(120, render=2)
    for a in hooks:
        nds.hook("exec", a, None)
    s = nds.screens()
    return texts, hashlib.sha1(s[:len(s) // 2]).hexdigest()


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    after = lcg_next(SEED)
    for n in (10, 7, 1):
        got = ran(nds, words(439, 0x8004, n), 439)
        check(f"439 n {n}", got[0] == (after >> 16) % n and got[1] == after and got[3] == 1, got)
    got = ran(nds, words(40, 0x8005, 10) + words(439, 0x8004, 0x8005), 439)
    check("439 n through a variable", got[0] == (after >> 16) % 10 and got[1] == after and got[3] == 1, got)
    for n in (10, 7, 100, 0xFFFF):
        got = ran(nds, words(440, 0x8004, n), 440)
        check(f"440 n {n}", got[0] == (after >> 16) % n and got[1] == after and got[3] == 1, got)
    got = ran(nds, words(40, 0x8005, 100) + words(440, 0x8004, 0x8005), 440)
    check("440 n through a variable", got[0] == (after >> 16) % 100 and got[1] == after and got[3] == 1, got)
    by44 = shown(nds, words(44, 5))
    by45 = shown(nds, words(40, 0x8004, 0x0105) + words(45, 0x8004))
    check("45 0x0105 as 44 5", by45 == by44 and by44[0][-1:] == [5], (by44, by45))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
