"""Command 60 (script-commands/000-099.md, Command 60), from the house state of script_commands.py: as the test-bed
script's 73 starts, the script after 73 is rewritten to `60`, a cry and 2 (end). Watched: the frame 60 runs, the cry,
the hook the script's end calls (0x0203AB00) and the start menu's task (0x0203AC44), each by its first frame. Checked, each from a fresh load:
- with the zone's byte at +0x12 of its record (the RAM copy of the zone table) as in the ROM, the script goes on to its
  cry in 60's frame and ends there; the hook runs in that frame and the menu task from the next;
- with that byte 0 in every zone, no menu opens;
- with flag 0x967 set, the menu still opens (the picture, .harness/work/menu_after_01.png, shows the Great Marsh's).
The screens are written to .harness/work/menu_after_{no menu}{0x967}.png, 88 frames on. About 30 s. usage: run.sh script_menu_after.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HOOK, MENU_TASK = 0x0203AB00, 0x0203AC44
ZONES, ZONE_SIZE, ZONE_COUNT, MENU_BYTE = 0x020E601C, 24, 593, 0x12
FLAGS = 0x0227E1B0 + 0xFEC
MARSH_FLAG = 0x967


def ran(nds: Nds, no_menu: bool = False, marsh: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}
    if no_menu:
        for z in range(ZONE_COUNT):
            nds.write(ZONES + ZONE_SIZE * z + MENU_BYTE, b"\0")
    if marsh:
        b = nds.read(FLAGS + MARSH_FLAG // 8, 1)[0]
        nds.write(FLAGS + MARSH_FLAG // 8, bytes([b | 1 << MARSH_FLAG % 8]))

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(60) + words(76, 25, 0) + words(2))

    def menu(addr, size):
        if "menu" not in got:
            got["menu"] = frame[0]

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 60): lambda a, n: got.setdefault("at", frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0]), HOOK: lambda a, n: got.setdefault("hook", frame[0]),
             MENU_TASK: menu}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(90):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1, render=2 if f >= 88 else 0)
    for a in hooks:
        nds.hook("exec", a, None)
    nds.screenshot(str(ROOT / f".harness/work/menu_after_{int(no_menu)}{int(marsh)}.png"), screen="both")
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    opened = {"at": 1, "cry": 1, "hook": 1, "menu": 2}
    for name, case, want in (("as the ROM has it", (False, False), opened), ("place byte 0", (True, False), {"at": 1, "cry": 1}),
                             ("flag 0x967", (False, True), opened)):
        got = ran(nds, *case)
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
