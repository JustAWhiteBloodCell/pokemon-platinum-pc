"""The Distortion World's camera (docs/design/overworld-view.md, The field camera): zones 573 to 583 name setting 4 in
their headers, the insides' flat one, and the game sets up another. From the house state of script_commands.py the
test-bed script warps (190) to 579, which loads overlay 9, then to each zone, and the camera block is read. Printed for
each zone: the block's distance, angles, half field of view, flat mark, planes and the eye from the target.
About 2 min. usage: run.sh distortion_camera.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import zone_camera as zc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

FIRST, LAST, LOADS_OVERLAY, AT = 573, 583, 579, (15, 25)
WARP, END, FACING, READY = 190, 2, 1, 500


def main() -> int:
    nds, missing = Nds(sys.argv[1], jit=False), 0
    for zone in range(FIRST, LAST + 1):
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        script = sc.handler(nds, 73)
        nds.hook("exec", script, lambda a, n, z=zone: nds.write(
            nds.u32(nds.register("r0") + 8) + 2,
            words(WARP, LOADS_OVERLAY, 0, *AT, FACING, WARP, z, 0, *AT, FACING, END)))
        nds.hold("a")
        nds.run(4)
        nds.hold()
        nds.run(READY)
        nds.hook("exec", script, None)
        blocks = zc.find_camera(bytes(nds.region("main")))
        missing += len(blocks) != 1
        for block in blocks:
            got = zc.read_camera(nds, block)
            eye = [(e - t) / zc.ONE for e, t in zip(got["eye"], got["target"])]
            print(f"zone {zone}: distance {got['distance']} angles {got['angles']} half field of view "
                  f"{got['perspective']} flat {got['flat']} near {got['near'] / zc.ONE} far {got['far'] / zc.ONE} "
                  f"eye {eye}", flush=True)
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
