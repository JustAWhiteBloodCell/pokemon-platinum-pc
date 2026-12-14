"""Command 599, the Flower Shop's exchange (script-commands/500-599.md, Command 599), from the house state of
script_commands.py: the test-bed script after 73 rewritten to `599` and a cry of 0x8000 (set to 0x55 first), with B
pressed every 20 frames from frame 120. Checked: the script waits and goes on after the presses, with 0x8000 as it
was, the bag and the Fashion Case's accessory counts unchanged.
usage: run.sh script_flower_shop.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
ACCESSORIES = (BLOCK0 + 0x4E38, 0x40)  # the Fashion Case's record: accessory counts and backdrops (saves.md)
BAG = (BLOCK0 + 0x630, 0x770)  # the bag's eight pockets (saves.md, The bag)
KEPT = 0x55
FIRST_B = 120


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        log.append(("73", frame[0], nds.read(*ACCESSORIES), nds.read(*BAG)))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x8000, KEPT, 599, 76, 0x8000, 0, 2))

    def oncry(addr, size):
        log.append(("cry", frame[0], nds.register("r0"), nds.read(*ACCESSORIES), nds.read(*BAG)))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(900):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f >= FIRST_B and f % 20 == 0:
            nds.hold("b")
        elif f >= FIRST_B and f % 20 == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e for e in log if e[0] == "73"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    ok = bool(start and cry) and cry[2] == KEPT and cry[1] - start[1] > FIRST_B and cry[3] == start[2] and \
        cry[4] == start[3]
    print(f"{'ok' if ok else 'FAILED'}: 599: cry {cry[1] - start[1] if start and cry else None} frames after 73, "
          f"0x8000 {cry[2] if cry else None}, accessories and items unchanged: "
          f"{bool(cry and start) and cry[3] == start[2] and cry[4] == start[3]}", flush=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
