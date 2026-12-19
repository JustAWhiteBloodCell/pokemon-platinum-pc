"""Frontier command 5's wait (frontier-scripts.md, Effects), in the Battle Factory's scene started as in
frontier_factory_cases.py: its first 103 is overwritten with 103 19, then `5 N 0x8000` and 1. The frames from 5's
handler to the end's (1) are counted for N = 1, 2 and 30. The explainer's reading (factory-cmds-2.txt) has the
variable set to N and lowered each pass of the wait; the game goes on 2 N frames after 5, so a pass is every second
frame, which is what is checked.
About 1 min. usage: run.sh frontier_wait.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_factory_cases as fc  # noqa: E402
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WAIT = 5


def ran(nds: Nds, at: dict, frames: int) -> int | None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "done": False, "frame": 0}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v in (0x40B8, 0x40B9, 0x4003):
            nds.w16(sc.variable(v), 0)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(504, fc.SCENE) + bytes([fc.FACTORY]) + words(fc.END))

    def on103(addr, size):
        if got["done"]:
            return
        got["done"] = True
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == fc.CASE)
        nds.write(pc - 2, words(fc.CASE) + bytes([19, 0, 0]) + words(0x8007, WAIT, frames, 0x8000, fc.END))

    def on5(addr, size):
        got.setdefault("wait", got["frame"])

    def on_end(addr, size):
        if "wait" in got:
            got.setdefault("end", got["frame"])

    hooks = {sc.handler(nds, 73): on73, at[fc.CASE]: on103, at[WAIT]: on5, at[fc.END]: on_end}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(200):
        got["frame"] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "end" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got["end"] - got["wait"] if "end" in got else None


def main() -> int:
    at = {k: a for a, k in ff.handlers(Path(sys.argv[1]).read_bytes()).items()}
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for n in (1, 2, 30):
        got = ran(nds, at, n)
        ok = got == 2 * n
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 5 {n}: the script goes on {got} frames later", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
