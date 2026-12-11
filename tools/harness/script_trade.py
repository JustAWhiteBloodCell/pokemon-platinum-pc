"""Commands 550, 552, 677, 403, 553 and 554, an in-game trade from the script's side (script-commands/500-599.md, Commands
550-554), from the house state as trade_swap.py: the test-bed script after 73 is rewritten. Checked, each from a fresh
load:
- `150 387 17 0 0x800C; 550 2; 552 0x4000; 677; 403 0x4001; 554`, B pressed on the party screen: 0x4000 is 308, the
  species trade 2's trainer wants, and 0x4001 is 0xFF;
- the same with A pressed: 0x4001 is 0, the member under the cursor;
- with a second Turtwig given first, Right then A: 0x4001 is 1;
- `150 387 17 0 0x800C; 550 0; 553 0; 554`: 554 starts 2929 frames after 553: 30 to the demo, its 2825 (trade.md,
  The demo), and 74 back to the field.
Each case runs in its own process and logs the frames of 677, 403, 553 and 554 starting. About 2 minutes.
usage: run.sh script_trade.py ROM [case]
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

GIVE = sc.words(150, 387, 17, 0, 0x800C)
WANTED, PICK = 0x4000, 0x4001
UNSET = 0x1234
FIRST_PRESS, PRESS_EVERY = 60, 40   # frames after 677 starts
DEMO = 30 + 2825 + 74


def load_trade(n: int) -> bytes:
    return struct.pack("<HB", 550, n)


def run(rom: str, script: bytes, presses: list[str], frames: int) -> tuple[dict, int, int]:
    """Runs `script` after the test-bed 73, pressing each key of `presses` in turn once the party screen is open.
    Returns the frames each of 677, 403, 553 and 554 started, and the two variables."""
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    for v in (WANTED, PICK):
        nds.write(sc.variable(v), sc.words(UNSET))
    seen, frame = {}, [0]

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script + sc.words(2))

    hooks = {sc.handler(nds, 73): on73}
    for command in (677, 403, 553, 554):
        hooks[sc.handler(nds, command)] = lambda a, s, c=command: seen.setdefault(c, frame[0])
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    pressed = []
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        since = f - seen[677] if 677 in seen and 403 not in seen else -1
        if since >= FIRST_PRESS and (since - FIRST_PRESS) % PRESS_EVERY == 0 and len(pressed) < len(presses):
            nds.hold(presses[len(pressed)])
            pressed.append(f)
        elif pressed and f == pressed[-1] + 2:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    out = seen, nds.u16(sc.variable(WANTED)), nds.u16(sc.variable(PICK))
    nds.close()
    return out


def check(name: str, ok: bool, got) -> bool:
    print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
    return ok


def case(rom: str, which: int) -> bool:
    pick = GIVE + load_trade(2) + sc.words(552, WANTED, 677, 403, PICK, 554)
    if which == 0:
        seen, wanted, slot = run(rom, pick, ["b"], 400)
        return (check("552 gives trade 2's wanted species", wanted == 308, (seen, wanted)) &
                check("B leaves the party screen: 403 gives 0xFF", slot == 0xFF, slot))
    if which == 1:
        seen, _, slot = run(rom, pick, ["a"], 400)
        return check("A picks the first member", slot == 0, (seen, slot))
    if which == 2:
        seen, _, slot = run(rom, GIVE + pick, ["right", "a"], 450)
        return check("Right then A picks the second", slot == 1, (seen, slot))
    seen, _, _ = run(rom, GIVE + load_trade(0) + sc.words(553, 0, 554), [], DEMO + 200)
    gap = seen[554] - seen[553] if 553 in seen and 554 in seen else None
    return check("553 to 554, frames", gap == DEMO, (seen, gap))


CASES = 4


def main() -> int:
    if len(sys.argv) == 3:
        return 0 if case(sys.argv[1], int(sys.argv[2])) else 1
    failed = 0
    for which in range(CASES):
        failed += subprocess.run([sys.executable, "-I", __file__, sys.argv[1], str(which)]).returncode != 0
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
