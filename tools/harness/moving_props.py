"""How the maps' building models that move by themselves are run, from the test-bed script with a warp (190). The
explainer named the manager (field + 0x50) and its 16 slots, one for each running animation.
`areas`: for one zone of each area, the members of bm_anime.narc in the slots, beside those that bm_anime_list.narc
gives for the area's building list when bit 0 of its byte 1 is clear. About 5 min.
`step`: in zone 3 each slot's frame on every frame, then with the start menu open, and through a full-screen menu.
`start`: the sea of zone 172 after warps at three times: the frames from the field's start to each change of its picture;
then after a full-screen menu closed at two times.
`tree`: the honey tree of zone 353 with each kind of shaking and the edges of the minutes: how many pictures it has in a
round, 2 at most where it stands still (one is the field's coming).
`still`: command 298 while that tree shakes: the frames until it looks as one that never shook.
`slope`: the slope of zone 356 walked up and down: the frames from each step's start to that of its animation, and how
long it plays. `switch`: the Pastoria Gym's water switches, each pressed by command 368 on its tile: the frame each shows, with the
water at the level the gym starts with, and at each change from the press on. These three take about 2 min.
usage: run.sh moving_props.py ROM [areas] [step] [start] [tree] [still] [slope] [switch]
"""
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "re"))
import check_maps as maps  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from script_commands import words  # noqa: E402

FIELD, MANAGER, SLOTS, SLOT, COUNT = 0x80, 0x50, 0x10, 0x28, 16
OBJECT, USED, MEMBER, PAUSED, WANTED = 0x00, 0x04, 0x0C, 0x10, 0x18
STARTED = 0x021D3A50  # called for each model of the area's list as the field starts
ONE, READY = 0x1000, 200
GYM, SWITCHES, LAST = 122, (13, 12, 11), 14  # the switches' members by the level each sets, and their last frame
RAM, RAM_END = 0x02000000, 0x02400000
TOWN, SEA = (3, 176, 764), (172, 848, 599)
SEA_PART, WIDTH = (130, 158), 256
TREE, TREE_PLACE, TREE_PART = 3, (353, 311, 712), (90, 166, 0, 80)  # its record, a tile south of it, and its pixels
RECORDS, RECORD = 0x0227E1B0 + 0x7F34 + 4, 8  # the save's honey trees
STILL, STILL_WAIT = 298, 85  # the command, and command 3's count before it
SLOPE, COLUMN, ABOVE, BELOW = 356, 553, 677, 682
BOTTOM, TOP = 20, 21  # bm_anime.narc members, for the tiles 0xDA and 0xD9
PLAYER, MAP_OBJECT, TILE_Z, PLAYING = 0x3C, 0x30, 0x60, 0x290  # PLAYING: the manager's two records of slopes


class Field:
    def __init__(self, nds: Nds, zone: int, x: int, z: int, wait: int = 0, then: tuple = (), ready: int = READY):
        """The player in the zone, `wait` frames later than usual, `ready` after the warp began. `then`: the script's next
        command."""
        self.nds, self.frame, self.starts, self.at = nds, 0, [], 0
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        nds.run(wait + 1)

        def on73(addr, size):
            self.at = nds.u32(nds.register("r0") + FIELD)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, x, z, 1, *then, 2))

        script = sc.handler(nds, 73)
        nds.hook("exec", script, on73)
        nds.hook("exec", STARTED, self.started)
        nds.hold("a")
        self.run(4)
        nds.hold()
        self.run(ready)
        nds.hook("exec", script, None)

    def started(self, addr, size):
        if not self.starts or self.starts[-1] < self.frame - 1:
            self.starts.append(self.frame)

    def run(self, frames: int, render: int = 0) -> None:
        for _ in range(frames):
            self.nds.run(1, render=render)
            self.frame += 1

    def slots(self) -> list[tuple]:
        """Member, frame, paused and plays wanted of each slot in use."""
        manager, out = self.nds.u32(self.at + MANAGER), []
        for k in range(COUNT if RAM <= manager < RAM_END else 0):
            slot = manager + SLOTS + SLOT * k
            animation = self.nds.u32(slot + OBJECT)
            if self.nds.u32(slot + USED) and RAM <= animation < RAM_END:
                wanted = struct.unpack("<i", self.nds.read(slot + WANTED, 4))[0]
                out.append((self.nds.u32(slot + MEMBER), self.nds.u32(animation) / ONE, self.nds.u32(slot + PAUSED),
                            wanted))
        return out


def areas(nds: Nds, rom: Rom) -> int:
    ids = {name: k for k, name in rom.names.items()}
    archive = lambda name: Narc(rom.file(ids[name]))  # noqa: E731
    records, lists, moving = archive(maps.AREAS), archive(maps.AREA_BUILDINGS), archive("arc/bm_anime_list.narc")
    seen, failed, models = set(), 0, set()
    for zone in range(1, maps.ZONES):
        area = nds.read(maps.ZONE_TABLE + maps.ZONE_SIZE * zone, 1)[0]
        if area in seen:
            continue
        seen.add(area)
        built = lists.member(struct.unpack_from("<H", records.member(area))[0])
        expected = []
        for model in struct.unpack_from(f"<{struct.unpack_from('<H', built)[0]}H", built, 2):
            entry = bytes(moving.member(model))
            members = [m for m in struct.unpack_from(f"<{len(entry) // 4 - 1}i", entry, 4) if m >= 0]
            if members and entry[1] & 1 == 0:
                expected += [(m, entry[2]) for m in members]
                models |= {model} if entry[1] == 0 else set()
        got = Field(nds, zone, 12, 8).slots()
        ok = [(m, p) for m, _, p, _ in got] == expected
        failed += not ok
        print("ok  " if ok else "FAIL", f"area {area} zone {zone}: slots {got} expected {expected}", flush=True)
    print(f"{len(seen)} areas, {failed} differ; {len(models)} models with bytes 1 0 are in their lists", flush=True)
    return failed


def frames(field: Field, name: str, count: int) -> None:
    rows = []
    for _ in range(count):
        field.run(1)
        rows.append([f for _, f, _, _ in field.slots()])
    print(name, "starts", field.starts, "frames", rows, flush=True)


def step(nds: Nds) -> None:
    field = Field(nds, *TOWN)
    print("slots", field.slots(), flush=True)
    frames(field, "still", 40)
    for name, key, after in (("start menu", "x", 40), ("its screen", "a", 240), ("back", "b", 240), ("closed", "b", 40)):
        nds.hold(key)
        field.run(4)
        nds.hold()
        frames(field, name, after)


def sea(field: Field) -> list[int]:
    """The frames from the field's last start to each change of the sea's picture."""
    born, last, changes = field.starts[-1], None, []
    for _ in range(200):
        field.run(1, render=1)
        now = field.nds.screens()[SEA_PART[0] * WIDTH * 3:SEA_PART[1] * WIDTH * 3]
        if last is not None and now != last:
            changes.append((field.frame - born, zlib.crc32(now) & 0xFFFF))
        last = now
    return changes


def start(nds: Nds) -> None:
    for wait in (0, 34, 77):
        field = Field(nds, *SEA, wait)
        print(f"wait {wait}: field started at {field.starts}, changes {sea(field)}", flush=True)
    for closed in (240, 293):  # a full-screen menu, closed at two times of the round
        field = Field(nds, *SEA)
        for key, after in (("x", 40), ("a", closed), ("b", 240), ("b", 60)):
            nds.hold(key)
            field.run(4)
            nds.hold()
            field.run(after)
        print(f"menu {closed}: field started at {field.starts}, changes {sea(field)}", flush=True)


class TreeField(Field):
    """The player below the tree, whose record is `record` as its block loads."""
    def __init__(self, nds: Nds, record: tuple, then: tuple = ()):
        self.record = struct.pack("<i4B", *record)
        super().__init__(nds, *TREE_PLACE, then=then)

    def picture(self) -> int:
        self.run(1, render=1)
        screen, (left, right, top, bottom) = self.nds.screens(), TREE_PART
        return zlib.crc32(b"".join(screen[(y * WIDTH + left) * 3:(y * WIDTH + right) * 3] for y in range(top, bottom)))

    def started(self, addr, size):
        self.nds.write(RECORDS + RECORD * TREE, self.record)
        super().started(addr, size)


def tree(nds: Nds) -> int:
    failed = 0
    for minutes, kind, shakes in ((500, 0, False), (500, 1, True), (500, 2, True), (500, 3, True), (1080, 2, True),
                                  (1081, 2, False), (0, 2, False), (2, 2, True)):
        field, seen = TreeField(nds, (minutes, 0, 0, 1, kind)), set()
        for _ in range(52):
            seen.add(field.picture())
        ok = (len(seen) > 2) == shakes
        failed += not ok
        print("ok  " if ok else "FAIL", f"{minutes} minutes, kind {kind}: {len(seen)} pictures", flush=True)
    return failed


def still(nds: Nds) -> int:
    """298 while the tree shakes: the frames until its picture is, and stays, that of a tree that never shook."""
    failed, rest = 0, None
    for kind in (0, 1, 2, 3):
        stopped = []
        nds.load(str(sc.HOUSE))
        nds.hook("exec", sc.handler(nds, STILL), lambda a, n: stopped.append(True))
        field = TreeField(nds, (500, 0, 0, 1, kind), (3, STILL_WAIT, 0x800C, STILL))
        before, after = [], []
        for _ in range(180):
            picture = field.picture()
            (after if stopped else before).append(picture)
        nds.hook("exec", sc.handler(nds, STILL), None)
        if rest is None:
            rest = after[-1]
        moving = [k for k, picture in enumerate(after) if picture != rest]
        frames = moving[-1] + 1 if moving else 0
        ok = bool(stopped) and (len(set(before[1:])) > 1) == (kind != 0) and frames <= 4
        failed += not ok
        print("ok  " if ok else "FAIL", f"298 on kind {kind}: still {frames} frames after", flush=True)
    return failed


def slope(nds: Nds) -> int:
    failed = 0
    for key, z, want in (("up", BELOW, [BOTTOM]), ("down", ABOVE, [TOP, BOTTOM])):
        field = Field(nds, SLOPE, COLUMN, z)
        manager = nds.u32(field.at + MANAGER)
        player = nds.u32(nds.u32(field.at + PLAYER) + MAP_OBJECT)
        last, moved, on, plays = z, 0, {}, []
        nds.hold(key)
        for frame in range(68 if key == "up" else 80):
            field.run(1)
            words_ = [nds.u32(manager + PLAYING + 4 * k) for k in range(8)]
            now = {words_[k + 3] for k in (0, 4) if words_[k]}
            for member in now - on.keys():
                on[member] = (frame, frame - moved)
            for member in on.keys() - now:
                began, after = on.pop(member)
                plays.append((member, after, frame - began))
            tile = nds.u32(player + TILE_Z)  # changes as a step ends and the next starts
            if tile != last:
                last, moved = tile, frame
        nds.hold()
        ok = [m for m, _, _ in plays] == want and all(a == 4 and 38 <= n <= 40 for _, a, n in plays)
        failed += not ok
        print("ok  " if ok else "FAIL", f"{key}: member, frames after the last tile, frames played {plays}", flush=True)
    return failed


def switch(nds: Nds) -> int:
    failed = 0
    for pressed, (x, z) in enumerate(((9, 14), (17, 9), (3, 6))):
        field, rows, at = Field(nds, GYM, x, z, then=(368,), ready=30), [], []
        for frame in range(180):
            field.run(1)
            shown = {member: int(f) for member, f, _, _ in field.slots()}
            row = [shown.get(member) for member in SWITCHES]
            if None not in row and row != (rows[-1] if rows else None):
                rows.append(row)
                at.append(frame)
        start = rows.index([0, LAST, 0])  # the frames before are the field's coming
        want = [[k if level == pressed else LAST - k for level in range(3)] for k in range(1, LAST + 1)]
        ok = rows[start + 1:] == want and at[-1] - at[start + 1] == 2 * (LAST - 1)
        failed += not ok
        print("ok  " if ok else "FAIL", f"level {pressed}: {rows[start:]} over {at[-1] - at[start + 1]} frames", flush=True)
    return failed


def main() -> int:
    nds, failed = Nds(sys.argv[1], jit=False), 0
    if "step" in sys.argv:
        step(nds)
    if "start" in sys.argv:
        start(nds)
    if "areas" in sys.argv:
        failed += areas(nds, Rom(Path(sys.argv[1]).read_bytes()))
    if "tree" in sys.argv:
        failed += tree(nds)
    if "still" in sys.argv:
        failed += still(nds)
    if "slope" in sys.argv:
        failed += slope(nds)
    if "switch" in sys.argv:
        failed += switch(nds)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
