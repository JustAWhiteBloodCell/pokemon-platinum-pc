"""Command 800's swirl (docs/design/field-menus.md, The swirl), from the house state of script_commands.py: as the
test-bed script's 73 starts, the script after it is rewritten to `800` and a cry. Frames count from 800's. Checked:
- the archive list's entry 0x30 (demo/title/titledemo.narc) is opened 10 frames after 800, and its member 0x10 read
  as a model;
- the 3D drawing routine (0x02017294) runs 11 frames after 800, then on every other frame from 12 to 260;
- the camera (the block the camera routine 0x020203D4 is given) keeps the eye at (0, 0xA0000, 0x3C0), the point
  looked at (0, 0, 0), up (0, 0x1000, 0), aspect 0x1555, near 0 and far 0x12C000, while the perspective angle (+0x46)
  falls: 4004 at frame 11, 3944 at 12, 3885 at 14, 148 at 250 and 84 at 258 and 260, and the half field of view's
  sine and cosine follow it (1533 and 3798 at 4004, 31 and 4096 at 84);
- the main screen's master brightness: 16 sixteenths toward black at 11, one less every 2 frames to 0 at 42; from
  222 it rises again, to 16 at 258 (fadeLevel's 20 steps);
- sound 0x5D3 starts 76 frames after 800, and the cry comes 266 frames after it.
The explainer named the routines. About 1 min. usage: run.sh menu_swirl.py ROM [PICTURES]
With PICTURES, the top screen 1 frame after frames 20, 60, 100, 140, 180 and 210 is written there as game_N.png, to set
beside swirl_screen_test's (PT_SWIRL_PICTURES).
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

OPEN_ARCHIVE, READ_MODEL, DRAW_3D, CAMERA, PLAY_SOUND = 0x02006C24, 0x020170D8, 0x02017294, 0x020203D4, 0x02005748
SWIRL_ARCHIVE, SWIRL_MODEL, SWIRL_SOUND = 0x30, 0x10, 0x5D3
BRIGHTNESS = 0x0400006C
FRAMES = 280
SHOTS = (20, 60, 100, 140, 180, 210)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    pictures = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, cameras = [0], [], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(800, 76, 1, 0, 2))

    def sound(addr, size):
        if nds.register("r0") == SWIRL_SOUND:
            log.append(("sound", frame[0]))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 800): lambda a, s: log.append(("800", frame[0])),
             OPEN_ARCHIVE: lambda a, s: log.append(("open", frame[0], nds.register("r0"))),
             READ_MODEL: lambda a, s: log.append(("model", frame[0], nds.register("r2"))),
             DRAW_3D: lambda a, s: log.append(("draw", frame[0])),
             CAMERA: lambda a, s: cameras.setdefault(frame[0], nds.register("r0")),
             PLAY_SOUND: sound, sc.CRY: lambda a, s: log.append(("cry", frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    blocks, levels, start = {}, {}, None
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        shot = start is not None and f - start - 1 in SHOTS and pictures is not None
        nds.run(1, render=2 if shot else 0)
        if start is None and any(e[0] == "800" for e in log):
            start = next(e[1] for e in log if e[0] == "800")
        if f in cameras:
            blocks[f] = nds.read(cameras[f], 0x4C)
        levels[f] = nds.u32(BRIGHTNESS) & 0x1F
        if shot:
            nds.screenshot(pictures / f"game_{f - start - 1}.png")
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    at = lambda kind: [e[1] - start for e in log if e[0] == kind]  # noqa: E731
    opened = [e[1] - start for e in log if e[0] == "open" and e[2] == SWIRL_ARCHIVE]
    models = [e[2] for e in log if e[0] == "model"]
    check("titledemo.narc opened 10 frames on, member 0x10 read as a model", opened == [10] and SWIRL_MODEL in models,
          (opened, models))
    draws = at("draw")
    check("drawn at 11, then every other frame from 12 to 260", draws == [11] + list(range(12, 261, 2)),
          (draws[:4], draws[-2:], len(draws)))
    angle = {f - start: struct.unpack_from("<H", b, 0x46)[0] for f, b in blocks.items()}
    view = {f - start: struct.unpack_from("<2i", b, 0) for f, b in blocks.items()}
    fixed = {struct.unpack_from("<3i3i3i3i", b, 8) for b in blocks.values()}
    check("the camera's eye, target, up and planes stay", fixed == {(0x1555, 0, 0x12C000, 0, 0xA0000, 0x3C0, 0, 0, 0,
                                                                         0, 0x1000, 0)}, fixed)
    want = {11: 4004, 12: 3944, 14: 3885, 250: 148, 258: 84, 260: 84}
    check("the perspective angle falls", all(angle.get(f) == a for f, a in want.items()),
          {f: angle.get(f) for f in want})
    check("the half field of view's sine and cosine follow", view.get(11) == (1533, 3798) and view.get(258) == (31, 4096),
          (view.get(11), view.get(258)))
    shown = {f - start: v for f, v in levels.items() if f >= start}
    check("fade in: 16 at 11, 15 at 12, 0 from 42 to 221", shown.get(11) == 16 and shown.get(12) == 15 and
          shown.get(41) == 1 and all(shown.get(f) == 0 for f in range(42, 222)), [shown.get(f) for f in (11, 12, 41, 42)])
    check("fade out: 1 at 222, 4 at 230, 16 at 258", shown.get(222) == 1 and shown.get(230) == 4 and
          shown.get(258) == 16, [shown.get(f) for f in (222, 230, 258)])
    check("sound 0x5D3 at 76, the cry at 266", at("sound") == [76] and at("cry") == [266], (at("sound"), at("cry")))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
