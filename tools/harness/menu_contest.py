"""Command 404's party screen (field-menus.md, The contest's pick), from the house state of script_commands.py: as
the test-bed script's 73 starts, the script after it is rewritten to gifts (150) of Turtwig and Chimchar at level 5
and `404 0 B C 0` with B = 1 and C = 0, then 405; as 404 starts, Turtwig's ribbon word (section C + 0x18) is set to 1,
so Turtwig may enter and Chimchar may not. Frames count from 404's start (S). Checked, each from a fresh load, the
upper screen against pt_menu --contest, every pixel at 5 bits a colour: the screen at S+148 (the able and unable
labels, the icons in frame 1); A at S+150, the menu for Turtwig at S+175; right at S+150 and A at S+190, the menu
for Chimchar at S+225. Differing pictures are kept in DIR as CASE.game.ppm and CASE.ppm. About 1 min.
usage: run.sh menu_contest.py ROM DIR [PT_MENU] (build/check-sdk/pt_menu by default)
"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
import script_id_lottery as lot  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PICK, RESULT, TURTWIG, CHIMCHAR, LEVEL = 404, 405, 387, 390, 5
RIBBONS_AT, KEY_FROM, KEY_EVERY, KEY_FOR = 0x18, 150, 40, 4
# Case: the keys from S+150, 40 frames apart; the frame shot; pt_menu's options.
CASES = {"open": ([], 148, ["--contest", "1", "--icon-frame", "1"]),
         "menu": (["a"], 175, ["--contest", "1,0,0"]),
         "unable": (["right", "a"], 225, ["--contest", "1,1,0", "--cursor", "1"])}


def shot(nds: Nds, keys: list, at: int) -> bytes:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, start = [0], [None]
    script = words(150, TURTWIG, LEVEL, 0, 0x800C, 150, CHIMCHAR, LEVEL, 0, 0x800C, 40, 0x8004, 1, 40, 0x8005, 0,
                   PICK, 0, 0x8004, 0x8005, 0, RESULT, 0x8001, 0x8002) + words(2)

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def onpick(a, n):
        start[0] = frame[0]
        lot.setbytes(nds, bt.PARTY, [("C", RIBBONS_AT, 1)])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, PICK): onpick}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    picture = b""
    for f in range(2000):
        frame[0] = f
        if f == 4:
            nds.hold()
        t = f - start[0] if start[0] is not None else -1
        for i, key in enumerate(keys):
            if t == KEY_FROM + KEY_EVERY * i:
                nds.hold(key)
            if t == KEY_FROM + KEY_EVERY * i + KEY_FOR:
                nds.hold()
        nds.run(1, render=2 if t in (at - 1, at) else 0)
        if t == at:
            picture = bytes(nds.screens())[:256 * 192 * 3]
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return picture


def main() -> int:
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    pt_menu = sys.argv[3] if len(sys.argv) > 3 else str(ROOT / "build/check-sdk/pt_menu")
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = False
    for case, (keys, at, options) in CASES.items():
        game = shot(nds, keys, at)
        mine_file = out / f"{case}.ppm"
        subprocess.run([pt_menu, "--rom", sys.argv[1], "--picture", str(mine_file), *options], check=True,
                       env={"ASAN_OPTIONS": "detect_leaks=0"})
        mine = mine_file.read_bytes().split(b"\n", 3)[3]
        differ = sum(any(a >> 3 != b >> 3 for a, b in zip(mine[i:i + 3], game[i:i + 3]))
                     for i in range(0, len(mine), 3)) if game else -1
        print(f"{'ok  ' if differ == 0 else 'FAIL'} {case} at S+{at}: {differ} pixels differ", flush=True)
        if differ:
            failed = True
            (out / f"{case}.game.ppm").write_bytes(b"P6\n256 192\n255\n" + game)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
