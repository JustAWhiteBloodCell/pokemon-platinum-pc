"""A joint animation's absent parts (animations-3d.md, Joints), on three buildings that stand in the field, from the
house state of script_commands.py: the player warps beside one, and from one save state the joint's tag and data are
changed in RAM before each picture. A joint without a part draws as with that part constant at none (translation 0, no
rotation, scale 1), pixel for pixel, and not as with the model's own value for the node:
- translation: building 424 (zone 28), node 1, whose own is (0, 50, 0); also with bit 0, no data;
- rotation: building 540 (zone 559), node 1, whose own is a turn about x;
- scale: building 213 (zone 132), node 12, whose own is 4134 in 4096ths; also with the node's own made 3 in RAM.
About 1 min. usage: run.sh model_joint_parts.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from field_no_ground import warp  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

RAM, RAM_SIZE = 0x02000000, 0x400000
TOP = 256 * 192 * 3
ONE = 4096
SETTLE, SHOWN = 120, 6  # frames after the warp, and from a change to its picture
# A joint's tag (animations-3d.md, Joints).
NO_DATA, NO_T, T_CONSTANT, NO_R, R_CONSTANT, NO_S, S_CONSTANT = 0x1, 0x2, 0x38, 0x40, 0x100, 0x200, 0x3800
PIVOT = 0x8000  # a rotation index that names the pivot table


class Joint:
    """One joint of the animation with `frames` frames and `joints` joints, in the RAM of a zone the player warps to."""

    def __init__(self, nds: Nds, zone: int, x: int, z: int, frames: int, joints: int, index: int):
        if not warp(nds, zone, x, z, False):
            raise RuntimeError(f"no warp to zone {zone}")
        nds.run(SETTLE)
        self.nds, self.state = nds, ROOT / ".harness/work/model_joint_parts.dst"
        self.state.parent.mkdir(parents=True, exist_ok=True)
        nds.save(str(self.state))
        self.ram = bytes(nds.read(RAM, RAM_SIZE))
        head = b"J\0AC" + struct.pack("<2H", frames, joints)
        start = self.ram.find(head)
        if start < 0:
            raise RuntimeError(f"zone {zone} has no animation of {frames} frames and {joints} joints")
        self.at = RAM + start + struct.unpack_from("<H", self.ram, start + 20 + 2 * index)[0]
        self.pivots = RAM + start + struct.unpack_from("<I", self.ram, start + 12)[0]
        self.tag = nds.u32(self.at)

    def picture(self, tag: int, data: bytes = b"", others=()) -> bytes:
        """The top screen with the joint's tag and data (from +4) changed, and `others` (address, bytes) written."""
        self.nds.load(str(self.state))
        self.nds.write(self.at, struct.pack("<I", tag) + data)
        for address, value in others:
            self.nds.write(address, value)
        self.nds.run(SHOWN, render=2)
        return bytes(self.nds.screens())[:TOP]


def differ(a: bytes, b: bytes) -> int:
    return sum(a[i:i + 3] != b[i:i + 3] for i in range(0, TOP, 3))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, absent, none, own):
        nonlocal failed
        same, other = differ(absent, none), differ(absent, own)
        ok = same == 0 and other > 0
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {same} pixels from none, {other} from the node's own", flush=True)

    joint = Joint(nds, 28, 10, 13, 151, 2, 1)
    index = joint.tag & 0xFF000000
    none, own = (joint.picture(index | T_CONSTANT | NO_R | NO_S, struct.pack("<3i", 0, y * ONE, 0)) for y in (0, 50))
    check("no translation", joint.picture(index | NO_T | NO_R | NO_S), none, own)
    check("no data", joint.picture(index | NO_DATA), none, own)

    joint = Joint(nds, 559, 15, 36, 121, 3, 1)
    # Two entries of the pivot table: no rotation, then node 1's own.
    pivots = [(joint.pivots, struct.pack("<Hhh", 0, ONE, 0) + struct.pack("<Hhh", 40, 4034, -711))]
    translation = bytes(nds.read(joint.at + 4, sum(4 if joint.tag >> k & 1 else 8 for k in (3, 4, 5))))
    none, own = (joint.picture(joint.tag | R_CONSTANT, translation + struct.pack("<I", PIVOT | k), pivots)
                 for k in (0, 1))
    check("no rotation", joint.picture(joint.tag & ~R_CONSTANT | NO_R, b"", pivots), none, own)

    joint = Joint(nds, 132, 725, 596, 361, 14, 12)
    node = 4134
    none, own = (joint.picture(joint.tag & ~NO_S | S_CONSTANT, struct.pack("<6i", *(s, ONE * ONE // s) * 3))
                 for s in (ONE, node))
    absent = joint.tag & ~S_CONSTANT | NO_S
    check("no scale", joint.picture(absent), none, own)
    place = joint.ram.find(struct.pack("<3i", node, node, node))
    if place < 0:
        raise RuntimeError("building 213's model is not in RAM")
    grown = [(RAM + place, struct.pack("<3i", *[3 * ONE] * 3))]
    check("no scale, the node's own 3", joint.picture(absent, b"", grown), none, own)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
