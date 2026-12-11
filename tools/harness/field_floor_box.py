"""The lift's floor box (script-commands/200-299.md, Command 285), in the TV station's lift: from the house state of
script_commands.py, `190` to floor zone 11, up into the car (zone 18), left to the attendant, then A every 40
frames. The box's variable is 0x40CE; the window routines are 0x0201A7E8 (add) and 0x0201A8FC (remove). Checked, each
from a fresh load:
- as found: the variable reads 0xEEEE as 285's frame ends; the script later sets it to 0xFFFF, and the box's window
  (the one added in 285's frame) is removed in the frame it first reads 0xFFFF; a shot 60 frames after 285 is kept in
  .harness/work/floorbox;
- with the variable set to 0x1234 before the talk: 0xEEEE after 285 the same;
- with the variable set to 0xFFFF 30 frames after 285: the window is removed in that frame or the next;
- with PICTURE (pt_menu --floor-box 116, the floor the box shows here), every pixel it covers, placed a tile up and
  left of the box's tile (20, 1), equals the game's at 5 bits a colour, 60 frames after 285.
About 3 min. usage: run.sh field_floor_box.py ROM [PICTURE]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_warp_back as fw  # noqa: E402
import script_commands as sc  # noqa: E402
from menu_yesno import read_ppm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ADD_WINDOW, REMOVE_WINDOW = 0x0201A7E8, 0x0201A8FC
VARIABLE, OPEN, CLOSED = 0x40CE, 0xEEEE, 0xFFFF
FIRST_SAVED, SAVED_AT = 0x4000, 0xDAC  # the saved variables at block 0 + 0xDAC
LOCATIONS_AT = 0x1280  # section 6 in block 0 (saves.md)
FLOOR_BOX = 285
SHOT = 60
OUT = ROOT / ".harness/work/floorbox"
BOX_X, BOX_Y, TILE, SCREEN_W = 20, 1, 8, 256
CLEAR = b"\xff\x00\xff"


def differing(top: bytes, ppm) -> tuple[int, int]:
    """Pixels the picture covers, and of those how many differ from the game's at 5 bits a colour."""
    w, h, rgb = ppm
    shown = differ = 0
    for y in range(h):
        for x in range(w):
            ours = rgb[3 * (y * w + x):3 * (y * w + x) + 3]
            if ours == CLEAR:
                continue
            o = 3 * (((BOX_Y - 1) * TILE + y) * SCREEN_W + (BOX_X - 1) * TILE + x)
            shown += 1
            differ += any(a >> 3 != b >> 3 for a, b in zip(ours, top[o:o + 3]))
    return shown, differ


def variable_at(nds: Nds) -> int:
    save = nds.u32(fw.SAVE_POINTER)
    row = save + fw.LOCATIONS_SECTION * fw.SECTION_ROW
    assert nds.u32(row + fw.SECTION_OFFSET) == LOCATIONS_AT  # block 0 lies whole from save + 0x14
    return save + fw.BLOCKS + SAVED_AT + 2 * (VARIABLE - FIRST_SAVED)


def talk(nds: Nds, before: int | None, force_at: int | None, shoot: bool) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    field, cried = [], []

    def on73(addr, size):
        field.append(nds.u32(nds.register("r0") + fw.FIELD))
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(190, fw.FLOOR, 0, fw.DOOR_X, fw.DOOR_Z + 1, fw.UP) + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: cried.append(1)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(600):
        if f == 4:
            nds.hold()
        nds.run(1)
        if cried:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    nds.run(fw.SETTLE)
    nds.hold("up")
    for _ in range(400):
        nds.run(1)
        if nds.u32(nds.u32(field[0] + fw.LOCATION)) == fw.CAR:
            break
    nds.hold()
    nds.run(fw.SETTLE)
    sc.keys(nds, "left:20,none:10")
    at = variable_at(nds)
    if before is not None:
        nds.w16(at, before)
    frame, opened, removed, values, screens = [0], [], [], [], []
    added, box = [], []

    def on_add(a, n):
        if opened and not box and frame[0] == opened[-1]:
            box.append(nds.register("r1"))

    def on_remove(a, n):
        if box and nds.register("r0") == box[0]:
            removed.append(frame[0])

    hooks = {sc.handler(nds, FLOOR_BOX): lambda a, n: opened.append(frame[0]), ADD_WINDOW: on_add,
             REMOVE_WINDOW: on_remove}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    closed = None
    for f in range(1200):
        frame[0] = f
        if f % 40 < 3:
            nds.hold("a")
        else:
            nds.hold()
        since = f - opened[0] if opened else None
        if force_at is not None and since == force_at:
            nds.w16(at, CLOSED)
        nds.run(1, render=1 if shoot and since == SHOT else 0)
        if shoot and since == SHOT:
            OUT.mkdir(parents=True, exist_ok=True)
            nds.screenshot(OUT / "floor-box.png", "both")
            screens.append(nds.screens()[:SCREEN_W * 192 * 3])
        values.append(nds.u16(at))
        if opened and closed is None and values[-1] == CLOSED:
            closed = f
        if removed and f > removed[0] + 2:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    first = opened[0] if opened else None
    changes = [(k, v) for k, v in enumerate(values) if k == 0 or values[k - 1] != v]
    return {"screen": screens[0] if screens else None, "changes": changes[:8], "opened": first, "after": values[first] if first is not None else None, "closed": closed,
            "removed": next((r for r in removed if first is not None and r > first), None)}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    bad = 0

    def check(name, ok, got):
        nonlocal bad
        bad += 0 if ok else 1
        print(("ok   " if ok else "FAIL ") + name + ": " + repr(got))

    got = talk(nds, None, None, True)
    screen = got.pop("screen")
    if len(sys.argv) > 2:
        shown, differ = differing(screen, read_ppm(sys.argv[2])) if screen else (0, 0)
        check("the engine's box", shown > 0 and differ == 0, f"{differ} of {shown} pixels differ")
    check("as found: 0xEEEE after 285, removed as it reads 0xFFFF", got["after"] == OPEN
          and got["closed"] is not None and got["removed"] == got["closed"], got)
    got = talk(nds, 0x1234, None, False)
    got.pop("screen")
    check("set before: 0xEEEE after 285", got["after"] == OPEN, got)
    got = talk(nds, None, 30, False)
    got.pop("screen")
    check("set 30 frames after 285: removed then or next", got["removed"] is not None
          and 0 <= got["removed"] - (got["opened"] + 30) <= 1, got)
    print("all ok" if bad == 0 else f"{bad} failed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
