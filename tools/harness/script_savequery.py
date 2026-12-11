"""Commands 300 and 400 of the field menu's SAVE script (script-commands/300-399.md, Commands 300 and 400), from the
house state of
script_commands.py: as the test-bed script's 73 starts, the save handle (the pointer at 0x021C0794) is changed where a case
says and the test-bed script after 73 rewritten to the case's commands and a cry of 0x8004. Checked, each from a fresh load:
- `300 0x8004` with 0x8004 at 0x77 gives 1 as found (the handle's word + 4 at 0); + 4 at 1, + 8 at 0, + 0xC at 1: 2;
  + 4 at 1, + 8 and + 0xC at 0: 3; + 4 and + 8 at 1: 0; + 4 at 0, + 0xC at 1: 1; the cry comes in 300's frame;
- `400 n` with no key: the cry comes 2n + 1 frames after 400's frame (n 1, 2, 30, 45); with A pressed 9 frames after
  400, 11 frames; at 10 or 11, 13; B at 10, 13; X does not end it.
About 2 min. usage: run.sh script_savequery.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HANDLE = 0x021C0794


def ran(nds: Nds, command: int, patch: bytes, handle: dict | None = None, key: tuple | None = None) -> tuple:
    """The cry's argument and the frames from `command` to the cry; `key` is (frames after the command, key)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        for k, v in (handle or {}).items():
            nds.w32(nds.u32(HANDLE) + k, v)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 0x8004, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: log.append(("cmd", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    start = None
    for f in range(200):
        frame[0] = f
        if f == 4:
            nds.hold()
        start = next((e[1] for e in log if e[0] == "cmd"), None)
        if key and start is not None:
            if f == start + key[0]:
                nds.hold(key[1])
            if f == start + key[0] + 2:
                nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "cmd"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    status = words(40, 0x8004, 0x77) + words(300, 0x8004)
    for name, handle, want in (("as found (+4 0)", {}, 1), ("+4 1, +8 0, +0xC 1", {4: 1, 8: 0, 0xC: 1}, 2),
                               ("+4 1, +8 0, +0xC 0", {4: 1, 8: 0, 0xC: 0}, 3), ("+4 1, +8 1", {4: 1, 8: 1}, 0),
                               ("+4 0, +8 0, +0xC 1", {4: 0, 8: 0, 0xC: 1}, 1)):
        got = ran(nds, 300, status, handle)
        check(f"300 {name}", got == (want, 0), got)
    for name, n, key, want in (("400 1", 1, None, 3), ("400 2", 2, None, 5), ("400 30", 30, None, 61),
                               ("400 45", 45, None, 91), ("400 30, A at 9", 30, (9, "a"), 11),
                               ("400 30, A at 10", 30, (10, "a"), 13), ("400 30, A at 11", 30, (11, "a"), 13),
                               ("400 30, B at 10", 30, (10, "b"), 13), ("400 30, X at 10", 30, (10, "x"), 61)):
        got = ran(nds, 400, words(400, n), None, key)
        check(f"{name}: cry {want} frames after 400", got[1] == want, got[1])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
