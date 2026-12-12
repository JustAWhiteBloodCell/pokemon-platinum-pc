"""Command 336 (script-commands/300-399.md, Command 336), from the house state of script_commands.py: as the test-bed
script's 73 starts, the script after 73 is rewritten to a cry of 1, then `336` or nothing, then a cry of 2. Checked:
- with 336 the second cry comes 3 frames after the first; without it, in the same frame;
- the link work's pointer (0x021C084C, which the explainer named) is 0 before and after: offline, 336 ends no link.
About 30 s. usage: run.sh script_link_end.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LINK_END, LINK_WORK = 336, 0x021C084C


def cries(nds: Nds, between: bytes) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], []
    script = words(76, 1, 0) + between + words(76, 2, 0, 2)

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.append((frame[0], nds.u32(LINK_WORK)))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(got) >= 2:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return (got[1][0] - got[0][0], [w for _, w in got]) if len(got) == 2 else (None, got)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    with_it, without = cries(nds, words(LINK_END)), cries(nds, b"")
    check("336 waits 3 frames", with_it[0] == 3 and without[0] == 0, (with_it, without))
    check("no link work before or after", with_it[1] == [0, 0], with_it[1])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
