#!/usr/bin/env python3
"""The Battle Frontier scenes' rooms (frontier-scripts.md, The pictures): the game's picture against the engine's.

Record (in the harness): for each scene K, from the test bed, 708 K runs in place of the first field command 73 with the
field's 0x40B8, 0x40B9 and 0x4003 at 0; FRAME frames on (default 300), the upper screen goes to
.harness/box/rooms/sK.game.ppm, and sK.args gets pt_frontier_room's --place options from the main engine's BG3 and BG2
registers: --camera from BG3's scroll when the row's +0x22 is 1, and --back-y from BG2's y, less the camera's when the
row's +0x23 is 1; sK.skip gets the boxes of the shown sprites, and sK.blend the display and blending registers. It
prints each scene's registers, and the BG2 y of the Factory (K 3) each frame from 80 to 90.

Compare (outside the harness, after pt_frontier_room drew sK.ppm from sK.args): every pixel above the message box
(rows 0-143) outside the sprites' boxes must equal the game's at 5 bits a colour. Prints the count per scene; exits 1
if any differs.

usage: run.sh tools/harness/frontier_scene_rooms.py ROM K,K,... [FRAME]
       for k in K...; do
           pt_frontier_room --scene $k $(cat .harness/box/rooms/s$k.args) --picture .harness/box/rooms/s$k.ppm
       done
       python3 tools/harness/frontier_scene_rooms.py --compare K,K,...
About 10 s a scene, without the JIT.
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / ".harness/box/rooms"
W, H, TEXT_TOP = 256, 192, 144
IO, BGCNT, BG2_REF, BG3_REF, BLDCNT = 0x04000000, 0x08, 0x28, 0x38, 0x50
SCENE_TABLE, SCENE_STRIDE, CAMERA_SCROLLS, BACK_FOLLOWS = 0x0223F394, 0x28, 0x22, 0x23
OAM, OAM_ENTRIES = 0x07000000, 128
# OBJ sizes by shape (square, wide, tall) and size.
SIZES = [[(8, 8), (16, 16), (32, 32), (64, 64)], [(16, 8), (32, 8), (32, 16), (64, 32)],
         [(8, 16), (8, 32), (16, 32), (32, 64)]]


def sprite_boxes(oam: bytes) -> list:
    boxes = []
    for i in range(OAM_ENTRIES):
        a0, a1, _ = struct.unpack_from("<3H", oam, 8 * i)
        mode = (a0 >> 8) & 3
        shape = a0 >> 14
        if mode == 2 or shape == 3:
            continue  # hidden
        w, h = SIZES[shape][a1 >> 14]
        if mode == 3:
            w, h = 2 * w, 2 * h  # double size
        y = a0 & 0xFF
        x = a1 & 0x1FF
        x = x - 512 if x >= 256 else x
        y = y - 256 if y >= H else y
        boxes.append((x, y, x + w, y + h))
    return boxes


def record(rom: str, scenes: list, frames: int) -> int:
    import frontier_factory_cases as fc
    import script_commands as sc
    from nds import Nds
    from script_commands import words
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    got = {"on": False, "k": 0}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v in (0x40B8, 0x40B9, 0x4003):
            nds.w16(sc.variable(v), 0)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(504, fc.SCENE) + bytes([got["k"]]) + words(fc.END))

    nds.hook("exec", sc.handler(nds, 73), on73)
    OUT.mkdir(parents=True, exist_ok=True)
    for k in scenes:
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        got.update(on=False, k=k)
        for f in range(frames - 2):
            nds.hold("a") if f < 4 else nds.hold()
            nds.run(1)
            if k == 3 and 80 <= f <= 90:
                print(f"3 frame {f}: BG2 y {struct.unpack_from('<i', nds.read(IO + BG2_REF + 4, 4))[0] >> 8}")
        nds.hold()
        nds.run(2, render=2)
        top = nds.screens()[:W * H * 3]
        (OUT / f"s{k}.game.ppm").write_bytes(f"P6\n{W} {H}\n255\n".encode() + top)
        io = nds.read(IO, 0x60)
        (_, y2), (x3, y3) = struct.unpack_from("<2i", io, BG2_REF), struct.unpack_from("<2i", io, BG3_REF)
        row = nds.read(SCENE_TABLE + SCENE_STRIDE * k, SCENE_STRIDE)
        camera = (x3 >> 8, y3 >> 8) if row[CAMERA_SCROLLS] == 1 else (0, 0)
        back = ((y2 >> 8) - (camera[1] if row[BACK_FOLLOWS] == 1 else 0)) & 0xFF
        args = f"--camera {camera[0]},{camera[1]} --back-y {back}"
        (OUT / f"s{k}.args").write_text(args + "\n")
        boxes = sprite_boxes(nds.read(OAM, 8 * OAM_ENTRIES))
        (OUT / f"s{k}.skip").write_text("\n".join(",".join(map(str, b)) for b in boxes) + "\n")
        shown, blend = struct.unpack_from("<I", io, 0)[0] >> 8 & 0x1F, struct.unpack_from("<H", io, BLDCNT)[0]
        (OUT / f"s{k}.blend").write_text(f"layers {shown:#x}, blending {blend:#x}\n")
        print(f"{k}: {args}, {len(boxes)} sprites, layers {shown:#x}, blending {blend:#x}")
    return 0


def read_ppm(path: Path) -> bytes:
    data = path.read_bytes()
    head = data.split(b"\n", 3)
    if head[0] != b"P6" or head[1].split() != [str(W).encode(), str(H).encode()]:
        raise SystemExit(f"{path}: not a {W}x{H} PPM")
    return head[3]


def compare(scenes: list) -> int:
    failed = 0
    for k in scenes:
        game, ours = read_ppm(OUT / f"s{k}.game.ppm"), read_ppm(OUT / f"s{k}.ppm")
        boxes = [tuple(map(int, line.split(","))) for line in (OUT / f"s{k}.skip").read_text().split()]
        shown = differ = 0
        for y in range(TEXT_TOP):
            for x in range(W):
                if any(x0 <= x < x1 and y0 <= y < y1 for x0, y0, x1, y1 in boxes):
                    continue
                at = 3 * (y * W + x)
                shown += 1
                if any(a >> 3 != b >> 3 for a, b in zip(game[at:at + 3], ours[at:at + 3])):
                    differ += 1
        blend = (OUT / f"s{k}.blend").read_text().strip()
        print(f"{'ok  ' if differ == 0 else 'FAIL'} scene {k}: {differ} of {shown} pixels differ ({blend})")
        failed += differ != 0
    return 1 if failed else 0


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "--compare":
        sys.exit(compare([int(k) for k in sys.argv[2].split(",")]))
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    frame = int(sys.argv[3]) if len(sys.argv) == 4 else 300
    sys.exit(record(sys.argv[1], [int(k) for k in sys.argv[2].split(",")], frame))
