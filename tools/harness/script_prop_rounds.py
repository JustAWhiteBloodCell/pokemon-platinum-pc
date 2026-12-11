"""Commands 606 and 607, a prop animation started and waited for (script-commands/600-699.md, Commands 606 and 607),
from the house
state of script_commands.py: as the test-bed script's 73 starts, her script after 73 is rewritten to a warp (190) to
zone 494, then the case's commands and a cry. Zone 494's level script (file 347 entry 1) runs 606 as the zone loads, in
frame F; frames below are counted from F. `3 N` waits 2 × N frames here. Checked, each from a fresh load:
- the warp alone, and the warp and 606: the cry within 6 frames of F, the second 606 in the frame it runs: 606 does
  not wait;
- 607 at once: the cry at F + 131;
- 607 after waits putting it at F + 157, F + 241, F + 245, F + 249 and F + 407: the cry at F + 253, F + 253, F + 253,
  F + 375 and F + 497: the animation goes round every 122 frames after its first 131, and 607 goes on at the end of a
  round that is at least 8 frames off, else at the next;
- 607 twice, and 607, 606 and 607: the second 607 goes on 6 frames after the first; a 606 then starts nothing.
The explainer named the routines and the animation (0x1F0). About 2 min. usage: run.sh script_prop_rounds.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

START, WAIT_END, CRY, WAIT = 606, 607, 76, 3
WARP = words(190, 494, 0, 8, 8, 0)
FRAMES, AT_ONCE, PARKED = 1200, 6, 6


def wait(n: int) -> bytes:
    return words(WAIT, n, 0x800C)


# (name, commands after the warp, the cry's frame after F, or None for within AT_ONCE)
CASES = [("the warp alone", b"", None), ("606", words(START), None), ("607 at once", words(WAIT_END), 131),
         ("607 at F + 157", wait(75) + words(WAIT_END), 253), ("607 at F + 241", wait(117) + words(WAIT_END), 253),
         ("607 at F + 245", wait(119) + words(WAIT_END), 253),
         ("607 at F + 249", wait(117) + wait(1) + wait(1) + words(WAIT_END), 375),
         ("607 at F + 407", wait(200) + words(WAIT_END), 497)]


def ran(nds: Nds, commands: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {START: [], WAIT_END: []}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, WARP + commands + words(CRY, 1, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, s: got.setdefault("cry", frame[0]),
             sc.handler(nds, START): lambda a, s: got[START].append(frame[0]),
             sc.handler(nds, WAIT_END): lambda a, s: got[WAIT_END].append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    for name, commands, after in CASES:
        got = ran(nds, commands)
        if not got[START] or "cry" not in got:
            check(name, False, got)
            continue
        f, cry = got[START][0], got["cry"]
        ok = cry - f <= AT_ONCE if after is None else cry == f + after
        if name == "606":
            ok = ok and len(got[START]) == 2 and got[START][1] == cry
        if name.startswith("607 at F +"):
            ok = ok and got[WAIT_END][0] - f == int(name.split("+ ")[1])
        check(f"{name}: the cry {'at once' if after is None else f'at F + {after}'}", ok, (f, got))
    for name, commands in (("607 twice", words(WAIT_END, WAIT_END)), ("607, 606, 607", words(WAIT_END, START, WAIT_END))):
        got = ran(nds, commands)
        ends = got[WAIT_END]
        ok = "cry" in got and len(ends) == 2 and got["cry"] == ends[1] + PARKED and ends[1] == got[START][0] + 131
        check(f"{name}: the second 607 goes on {PARKED} frames after the first", ok, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
