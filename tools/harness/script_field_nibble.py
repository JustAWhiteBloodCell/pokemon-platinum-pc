"""Command 735, a field draw's low four bits of the high half (script-commands/700-799.md, Command 735), from the house state of
script_commands.py: as the test-bed script's 73 starts, her script after 73 is rewritten to `735 V` and a cry, V a
saved variable set to 0x1234 first. As 735 starts, the field generator (docs/re/rng.md, G1, at 0x021BFB14) is set to
a seed; at the cry, V and the generator are read. Checked, each seed from a fresh load (0x12345678, 0, 0xFFFFFFFF and
0x89ABCDEF): V is ((seed × 0x41C64E6D + 0x6073) >> 16) & 15 and the generator holds that one step, in the frame of the
command. The explainer named the routine and the generator. About 1 min. usage: run.sh script_field_nibble.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, RNG_LCG, Nds  # noqa: E402
from script_commands import words  # noqa: E402

NIBBLE, CRY = 735, 76
V, BEFORE = sc.LEFT_SIGN, 0x1234
MUL, ADD, LOW_BITS = 0x41C64E6D, 0x6073, 15
SEEDS = (0x12345678, 0, 0xFFFFFFFF, 0x89ABCDEF)


def ran(nds: Nds, seed: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    nds.write(sc.variable(V), words(BEFORE))
    got, frame, done = {}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(NIBBLE, V, CRY, 1, 0, 2))

    def on735(addr, size):
        got.setdefault("at", frame[0])
        nds.write(RNG_LCG, seed.to_bytes(4, "little"))

    def on_cry(addr, size):
        if "cry" not in got:
            got.update(cry=frame[0], v=nds.u16(sc.variable(V)), state=nds.u32(RNG_LCG))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, NIBBLE): on735, sc.CRY: on_cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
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
    for seed in SEEDS:
        step = (seed * MUL + ADD) & 0xFFFFFFFF
        want = {"v": step >> 16 & LOW_BITS, "state": step}
        got = ran(nds, seed)
        ok = got.get("cry") == got.get("at") and {k: got.get(k) for k in want} == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} seed {seed:#010x}: V {want['v']}, the generator one step on"
              + ("" if ok else f": {got}"), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
