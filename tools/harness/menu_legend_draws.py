"""Command 763's LCRNG draws and states (script-commands/700-799.md, Command 763), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 becomes 763 and a cry of species 1; KEY (a)
is held for 4 frames every EVERY frames from frame FROM. It logs each state of the three scenes as it is first run, each
message printed, each cry, and each LCRNG draw (0x0201D2E8) with its caller; and each pass of scene 2's three sprites
(their task 0x021D4414, r1 the record) with the record and the sprite's place.

Then it plays the spec's rules on their own from the pass the sprites leave the shared oval, with the ten targets read
from overlay 100 and the generator's state at the first draw, and checks that every draw falls on the same frame with
the same state, that every mode, angle, counter, size and target agrees on every pass, and that no place is more than
NEAR 4096ths of a pixel off. Exit 0 if all agree. Frames count from the command. About 1 min.
usage: run.sh menu_legend_draws.py ROM [EVERY FROM [KEY]]
"""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

LEGEND, CRY, SCRIPT_CRY = 763, 76, 1  # the script's cry is species 1's; the scene's own cries are others
STEP, LCRNG, PRINT = 0x0201D2E8, 0x021BFB14, 0x021D46C8
SCENES = {0: 0x021D39E4, 1: 0x021D14A8, 2: 0x021D2428}  # each scene's run routine, r0 its work, the state first
LAST_STATE = {0: 17, 1: 6, 2: 22}  # an address above can run other code once its overlay is gone
SPRITE_TASK, RECORD_SIZE, TARGETS, TARGET_COUNT = 0x021D4414, 0x44, 0x021D550C, 10
MODE, ORBIT, ANGLE, COUNTER, SIZE_X, SIZE_Y, TARGET = 3, 7, 8, 9, 10, 11, 12  # the record's words
OVAL, FLIGHT, CIRCLE = 1, 2, 3
SPRITES, ONE, SCREEN_Y = 3, 4096, 192  # the sprite's y is kept 192 below its place on the screen
NEAR = 8
FRAMES, HELD = 14000, 4
TURN, GROW, ENDS_BELOW = 360, 8, 12
ARRIVED, SPEED = 10, 3


def wave(degrees: int, cosine: bool = False) -> int:
    """The game's sine table: 4096 steps a turn, the angle to the nearest 65536th first."""
    index = ((degrees * 0x20000 + TURN) // (2 * TURN) & 0xFFFF) >> 4
    turn = index * 2 * math.pi / ONE
    return math.floor((math.cos(turn) if cosine else math.sin(turn)) * ONE + 0.5)


def single(value: float) -> float:
    return struct.unpack("<f", struct.pack("<f", value))[0]


def distance(dx: int, dy: int) -> int:
    square = ((dx * dx + ONE // 2) >> 12) + ((dy * dy + ONE // 2) >> 12)
    return (math.isqrt(square << 32) + (1 << 9)) >> 10


def towards(d: int, far: int) -> int:
    step = single(single(single(d / ONE) / single(far / ONE)) * SPEED) * ONE
    return int(step + (0.5 if step > 0 else -0.5))


class Sprite:
    def __init__(self, record, place):
        self.mode, self.angle, self.counter = record[MODE], record[ANGLE], record[COUNTER]
        self.size, self.target = [record[SIZE_X], record[SIZE_Y]], record[TARGET]
        self.x, self.y = place

    def known(self):
        return self.mode, self.angle, self.counter, *self.size, self.target

    def step(self, targets, draw):
        if self.mode == FLIGHT:
            dx, dy = (t * ONE - at for t, at in zip(targets[self.target], (self.x, self.y)))
            far = distance(dx, dy)
            if far < ARRIVED * ONE:
                self.target, self.mode = draw() % TARGET_COUNT, CIRCLE
                return
            self.angle = (self.angle + GROW) % TURN
            self.x += towards(dx, far) + wave(self.angle)
            self.y += towards(dy, far) + wave(self.angle, True)
            return
        self.angle = (self.angle + GROW) % TURN
        if self.angle < ENDS_BELOW:
            self.counter = (self.counter + 1) % SPRITES
            for axis in range(2):
                value = draw()
                self.size[axis] = (value % self.counter if self.counter else 0) + 1
            self.mode = FLIGHT
        self.x += 3 * self.size[0] * wave(self.angle)
        self.y += 3 * self.size[1] * wave(self.angle, True)


def check(passes, targets, draws) -> bool:
    start = next(i for i, p in enumerate(passes) if p[0][1][MODE] == CIRCLE)
    sprites = [Sprite(record, place) for _, record, place in passes[start]]
    real = [d for d in draws if d[0] >= passes[start][0][0]]
    state, made, off = real[0][2], [], 0
    for one in passes[start:]:
        for sprite, (frame, record, place) in zip(sprites, one):
            if sprite.known() != Sprite(record, place).known():
                print(f"frame {frame}: the rules give {sprite.known()}, the game {Sprite(record, place).known()}")
                return False
            off = max(off, abs(sprite.x - place[0]), abs(sprite.y - place[1]))

        def draw():
            nonlocal state
            made.append((one[0][0], state))
            state = (state * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
            return state >> 16

        for sprite in sprites:
            sprite.step(targets, draw)
    same = made == [(frame, before) for frame, _, before in real]
    print(f"the rules' draws from frame {real[0][0]}: {len(made)}, the game's {len(real)}, "
          f"{'the same' if same else 'NOT the same'}; places at most {off}/4096 of a pixel off")
    return same and off <= NEAR


def main() -> int:
    every, start = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (30, 100)
    key = sys.argv[4] if len(sys.argv) > 4 else "a"
    nds = Nds(sys.argv[1], jit=False)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, done, end, states = [0], [], [], {}
    draws, sprites, targets = [], [], []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(LEGEND, CRY, SCRIPT_CRY, 0, 2))

    def on_cry(addr, size):
        species = nds.register("r0")
        print(f"frame {frame[0]}: cry of species {species}", flush=True)
        if species == SCRIPT_CRY:
            end.append(frame[0])

    def on_draw(addr, size):
        draws.append((frame[0], nds.register("r14") & ~1, nds.u32(LCRNG)))
        if len(draws) <= 9:
            print(f"frame {frame[0]}: draw, returning to {draws[-1][1]:#x}", flush=True)

    def on_scene(scene):
        def go(addr, size):
            state = nds.u32(nds.register("r0"))
            if state <= LAST_STATE[scene] and states.get(scene) != state:
                states[scene] = state
                print(f"frame {frame[0]}: scene {scene} state {state}", flush=True)
        return go

    def on_sprite(addr, size):
        if not targets:
            flat = struct.unpack(f"<{2 * TARGET_COUNT}h", bytes(nds.read(TARGETS, 4 * TARGET_COUNT)))
            targets.extend(zip(flat[::2], flat[1::2]))
        record = struct.unpack("<17i", bytes(nds.read(nds.register("r1"), RECORD_SIZE)))
        place = struct.unpack("<2i", bytes(nds.read(nds.u32(record[0]), 8)))
        sprites.append((frame[0], record, (place[0], place[1] - SCREEN_Y * ONE)))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.CRY, on_cry)
    nds.hook("exec", STEP, on_draw)
    nds.hook("exec", PRINT, lambda a, s: print(f"frame {frame[0]}: prints entry {nds.register('r2')}", flush=True))
    for scene, routine in SCENES.items():
        nds.hook("exec", routine, on_scene(scene))
    nds.hook("exec", SPRITE_TASK, on_sprite)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    for f in range(FRAMES):
        frame[0] = f
        if f >= start and (f - start) % every == 0:
            nds.hold(key)
        elif f >= start and (f - start) % every == HELD:
            nds.hold()
        nds.run(1, render=0)
        if end:
            break
    if not end:
        print(f"no cry in {FRAMES} frames")
        return 1
    print(f"the script's cry at frame {end[0]}; {len(draws)} draws")
    passes = [sprites[i:i + SPRITES] for i in range(0, len(sprites) - SPRITES + 1, SPRITES)]
    return 0 if check(passes, targets, draws) else 1


if __name__ == "__main__":
    sys.exit(main())
