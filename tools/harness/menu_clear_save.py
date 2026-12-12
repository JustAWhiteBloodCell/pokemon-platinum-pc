"""Command 176's save screen between the Hall of Fame and the credits (field-menus.md, The game clear's save), from
menu_fame.py's set-up with A pressed at +1000 (P): the upper screen at frames P+N against pt_menu --clear-save, every
pixel at 5 bits a colour. The engine's screen counts from the scene's end, P+62. The game's write lasts as long as
its flash (the saved line's first letter at P+1655 in this run); the engine's lasts one turn of the clock after the
saving line, so from 2 frames before that letter its frames are the game's less 1,336. Checked frames: black at +100;
the box at +116 with no letter and no clock, the letters from +117 every 4 frames with the clock's pictures every 16;
the saved line from +1655, its clock gone at +1656; the fade out from +1790 to black at +1804. Differing pictures are kept in DIR as CASE.game.ppm and
CASE.ppm. About 2 min. usage: run.sh menu_clear_save.py ROM DIR [PT_MENU] (build/check-sdk/pt_menu by default)
"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PRESS, PRESS_FOR, SCENE_END = 1000, 2, 62
RESULT_GAME, RESULT_ENGINE = 1655, 319  # the saved line's first letter: in the game here, and in the engine
BEFORE = (100, 116, 117, 120, 140, 200, 245, 251, 300)
AFTER = (1653, 1654, 1655, 1656, 1700, 1742, 1760, 1790, 1796, 1804)


def engine_frame(n: int) -> int:
    return n - SCENE_END if n < RESULT_GAME - 2 else n - RESULT_GAME + RESULT_ENGINE


def game_pictures(rom: str) -> dict:
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, start, shots = [0], [None], {}

    def on_script(a, n):
        party = words(150, 387, 5, 0, 0x800C) + words(151, 390, 11) + words(150, 390, 7, 0, 0x800C)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, party + words(176) + words(2))

    def on_clear(a, n):
        if start[0] is None:
            start[0] = frame[0]

    nds.hook("exec", sc.handler(nds, 73), on_script)
    nds.hook("exec", sc.handler(nds, 176), on_clear)
    wanted = set(BEFORE + AFTER)
    nds.hold("a")
    for f in range(PRESS + max(wanted) + 60):
        frame[0] = f
        t = None if start[0] is None else f - start[0] - PRESS
        if f == 4 or t == PRESS_FOR:
            nds.hold()
        if t == 0:
            nds.hold("a")
        near = t is not None and (t in wanted or t + 1 in wanted)
        nds.run(1, render=2 if near else 0)
        if t in wanted:
            shots[t] = bytes(nds.screens())[:256 * 192 * 3]
        if t is not None and t >= max(wanted):
            break
    return shots


def main() -> int:
    out = Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    pt_menu = sys.argv[3] if len(sys.argv) > 3 else str(ROOT / "build/check-sdk/pt_menu")
    failed = False
    for n, game in sorted(game_pictures(sys.argv[1]).items()):
        mine_file = out / f"save-{n}.ppm"
        subprocess.run([pt_menu, "--rom", sys.argv[1], "--picture", str(mine_file), "--clear-save",
                        str(engine_frame(n))], check=True, env={"ASAN_OPTIONS": "detect_leaks=0"})
        mine = mine_file.read_bytes().split(b"\n", 3)[3]
        differ = sum(any(a >> 3 != b >> 3 for a, b in zip(mine[i:i + 3], game[i:i + 3]))
                     for i in range(0, len(mine), 3))
        print(f"{'ok  ' if differ == 0 else 'FAIL'} P+{n} (ours {engine_frame(n)}): {differ} pixels differ", flush=True)
        if differ:
            failed = True
            (out / f"save-{n}.game.ppm").write_bytes(b"P6\n256 192\n255\n" + game)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
