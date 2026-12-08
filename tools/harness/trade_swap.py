"""An in-game trade's swap and demo (docs/re/trade.md): as save_gift.py does, from the house state the test-bed script
after 73 is rewritten to `150 387 17 0 0x800C; 550 n; 553 0; 554; 2`: a level-17 Turtwig is given into the empty
party, then trade n's Pokémon replaces it with no talk and no party screen. Logged with the frame from the 73: the
received Pokémon's build (0x02246254) and the party write (0x02246234), the demo's init and exit (overlay 95, 0x02246C20 and 0x02246E1C), every sequence started (0x02005748),
every cry (0x0200590C, r0 and r1), the music's change (0x02004550, r1 the sequence), the fanfare (0x02006150), each
message printed (0x0201D738), the start of each of the demo's seven phases, and each change of bit 15 of 0x04000304
(which screen engine A draws on), and each change of either engine's master brightness, with frames from the demo's
init. With PT_TRADE_CHANGES set, every frame is drawn and the frames (from the
demo's init) on which each screen's picture or message box changed are printed as runs. With PT_TRADE_HOLD set to a key name, that key is held through the demo.

When the script has ended, party entry 0 is decrypted and compared with fld_trade.narc member n: species, held item,
the OT id, the six IVs in the record's order, the five contest values, the personality, the OT gender, the language,
the nickname and the OT name as message bank 370's entries n and n + 4 of msgdata/pl_msg.narc, and the level of the
member given. Also the received species' caught and seen bits, and the met fields as read (printed only).
With PT_TRADE_SHOTS set to a folder (in .harness/, never the repository), both screens are saved showing the engine's
frames 4, 54, 104 and on every 50 (the picture after the game runs demo frame d, counted from its init, is the
engine's frame d + 1), each file named by that frame;
PT_TRADE_SHOT_FRAMES (frames with commas) takes the shots on those frames instead. Cases, each in its own process: trades 0-3. About 1 minute each.
usage: run.sh trade_swap.py ROM [trade]
"""
import os
import pathlib
import zlib
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from check_text import read_bank  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

BLOCK0 = bt.PARTY - 0xA0
CAUGHT, SEEN = BLOCK0 + 0x132C, BLOCK0 + 0x136C
BUILD, WRITE, INIT, EXIT = 0x02246254, 0x02246234, 0x02246C20, 0x02246E1C
SEQUENCE, CRY, MUSIC = 0x02005748, 0x0200590C, 0x02004550
PHASES = (0x02247B6C, 0x02248590, 0x02249740, 0x02249F90, 0x0224A390, 0x0224ABC0, 0x0224B3D8)   # overlay 95
FANFARE, PRINT, POWER = 0x02006150, 0x0201D738, 0x04000304   # POWER bit 15: engine A on the top screen
BRIGHT = {"A": 0x0400006C, "B": 0x0400106C}   # each engine's master brightness: bits 0-4 the level, 14-15 the mode
TRADES, MESSAGES, BANK = "fielddata/pokemon_trade/fld_trade.narc", "msgdata/pl_msg.narc", 370
FRAMES = 3000
ROW, DEMO_LEAD = 256 * 3, 34   # bytes a screen row; the demo's init, frames after the 73
# Rows of the two screens stacked (top 0-191, bottom 192-383): each screen's picture above the message box, and its box.
REGIONS = ((0, 144), (144, 192), (192, 336), (336, 384))
REGION_NAMES = ("top", "top box", "bottom", "bottom box")
SHOT_FIRST, SHOT_EVERY = 4, 50   # demo frames of the shots
GIVEN_LEVEL = 17
END = 0xFFFF


def runs(frames: list[int]) -> list[str]:
    """Frames as runs of consecutive frames: "a-b" or "a"."""
    out, first = [], None
    for i, f in enumerate(frames):
        first = f if first is None else first
        if i + 1 == len(frames) or frames[i + 1] != f + 1:
            out.append(f"{first}-{f}" if f != first else str(f))
            first = None
    return out


def codes(words: list[int]) -> list[int]:
    return words[:words.index(END)] if END in words else words


def decode(n: Nds) -> tuple[int, dict, bytes]:
    e = n.read(bt.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    raw = struct.pack("<64H", *bt.crypt(list(struct.unpack_from("<64H", e, 8)), check))
    order = bt.ORDERS[(pid >> 13 & 31) % 24]
    battle = struct.pack("<50H", *bt.crypt(list(struct.unpack_from("<50H", e, 0x88)), pid))
    return pid, {c: raw[32 * order.index(c):32 * order.index(c) + 32] for c in "ABCD"}, battle


def dex(n: Nds, base: int, species: int) -> bool:
    return bool(n.read(base + (species - 1) // 8, 1)[0] >> (species - 1) % 8 & 1)


def case(rom_path: str, trade: int) -> bool:
    rom = Rom(pathlib.Path(rom_path).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    w = struct.unpack("<20I", Narc(rom.file(ids[TRADES])).member(trade))
    bank = read_bank(Narc(rom.file(ids[MESSAGES])).member(BANK))[1]
    nds = Nds(rom_path, jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    given_level = GIVEN_LEVEL
    start, log = [0], []

    def on73(addr, size):
        start[0] = nds.frame
        script = struct.pack("<5H", 150, 387, GIVEN_LEVEL, 0, 0x800C) + struct.pack("<HB", 550, trade) + struct.pack("<HH", 553, 0) + struct.pack("<HH", 554, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def mark(kind, *regs):
        return lambda a, s: log.append((nds.frame - start[0], kind, *(nds.register(r) for r in regs)))

    at = sc.handler(nds, 73)
    nds.hook("exec", at, on73)
    for addr, kind, regs in ((BUILD, "build", ("r2",)), (WRITE, "write", ("r2",)),
                             (EXIT, "exit", ()), (SEQUENCE, "sequence", ("r0",)), (CRY, "cry", ("r0", "r1")),
                             (MUSIC, "music", ("r0", "r1")), (FANFARE, "fanfare", ("r0",)), (PRINT, "print", ())):
        nds.hook("exec", addr, mark(kind, *regs))
    for phase, addr in enumerate(PHASES):
        nds.hook("exec", addr, lambda a, s, phase=phase: log.append((nds.frame - start[0], "phase", phase)))
    init = [None]

    def on_init(addr, size):
        init[0] = nds.frame

    nds.hook("exec", INIT, lambda a, s: (on_init(a, s), mark("init")(a, s)))
    held = os.environ.get("PT_TRADE_HOLD")
    nds.hold("a")
    shots, swaps = os.environ.get("PT_TRADE_SHOTS"), []
    listed = {int(f) for f in os.environ.get("PT_TRADE_SHOT_FRAMES", "").split(",") if f}
    bright = {name: [] for name in BRIGHT}
    changes = {} if os.environ.get("PT_TRADE_CHANGES") else None
    for f in range(FRAMES):
        if f == 4:
            nds.hold(*([held] if held else []))
        for name, reg in BRIGHT.items():
            v = nds.u16(reg)
            if not bright[name] or bright[name][-1][1] != v:
                bright[name].append((nds.frame - start[0] - DEMO_LEAD, v))
        top = nds.u16(POWER) >> 15 & 1
        if not swaps or swaps[-1][1] != top:
            swaps.append((nds.frame - start[0], top))
        demo = None if init[0] is None else nds.frame - init[0]
        # The picture after the game runs demo frame d is the engine's frame d + 1 (trade.md, The demo), which names
        # the shot. The frame before a shot is drawn too: the emulator draws 3D only on frames it renders.
        def shown(d):
            return shots and d is not None and (d in listed if listed else d >= SHOT_FIRST and (d - SHOT_FIRST) % SHOT_EVERY == 0)
        shot = shown(None if demo is None else demo + 1)
        before_shot = shown(None if demo is None else demo + 2)
        nds.run(1, render=1 if shot or before_shot or changes is not None else 0)
        if changes is not None:
            rgb = nds.screens()
            now = tuple(zlib.crc32(rgb[a * ROW:b * ROW]) for a, b in REGIONS)
            for name, before, after in zip(REGION_NAMES, changes.get("last", now), now):
                if before != after:
                    changes.setdefault(name, []).append(nds.frame - start[0] - DEMO_LEAD)
            changes["last"] = now
        if shot:
            nds.screenshot(Path(shots) / f"trade{trade}-{demo + 1:04d}.png", "both")
    nds.hook("exec", at, None)
    for line in log:
        print(trade, *line)
    print(trade, "engine A on top (frame, bit):", swaps)
    for name, changes_ in bright.items():
        print(trade, "brightness", name, " ".join(f"{f}:{v:04x}" for f, v in changes_))
    if changes is not None:
        changes.pop("last", None)
        for name, frames in changes.items():
            print(trade, "changed", name, runs(frames))
    pid, s, battle = decode(nds)
    a, b, c, d = s["A"], s["B"], s["C"], s["D"]
    ivs = struct.unpack_from("<I", b, 0x10)[0]
    got = {"species": struct.unpack_from("<H", a)[0], "item": struct.unpack_from("<H", a, 2)[0],
           "ot": struct.unpack_from("<I", a, 4)[0], "ivs": [ivs >> 5 * k & 31 for k in range(6)],
           "nicknamed": ivs >> 31, "contest": list(a[0x16:0x1B]), "pid": pid, "otGender": d[0x1C] >> 7,
           "language": a[0x0F], "nickname": codes(list(struct.unpack_from("<11H", c))),
           "otName": codes(list(struct.unpack_from("<8H", d))), "level": battle[4]}
    want = {"species": w[0], "item": w[15], "ot": w[8], "ivs": list(w[1:7]), "nicknamed": 1,
            "contest": list(w[9:14]), "pid": w[14], "otGender": w[16], "language": w[18],
            "nickname": codes(bank[trade]), "otName": codes(bank[trade + 4]), "level": given_level}
    ok = got == want and dex(nds, CAUGHT, w[0]) and dex(nds, SEEN, w[0])
    for k in want:
        if got[k] != want[k]:
            print(f"  {k}: got {got[k]}, want {want[k]}")
    met = {"metDate": list(d[0x13:0x16]), "metPlace": struct.unpack_from("<H", d, 0x18)[0], "ball": d[0x1B],
           "metLevel": d[0x1C] & 0x7F, "terrain": d[0x1D], "placeB": struct.unpack_from("<H", b, 0x1E)[0],
           "friendship": a[0x0C], "ability": a[0x0D], "fateful": b[0x18], "origin": c[0x17],
           "moves": list(struct.unpack_from("<4H", b)), "hp": struct.unpack_from("<2H", battle, 6),
           "experience": struct.unpack_from("<I", a, 8)[0], "dex": (dex(nds, CAUGHT, w[0]), dex(nds, SEEN, w[0]))}
    print(f"{'ok  ' if ok else 'FAIL'} trade {trade}: {met}")
    return ok


def main() -> int:
    if len(sys.argv) == 3:
        return 0 if case(sys.argv[1], int(sys.argv[2])) else 1
    failed = 0
    for trade in range(4):
        failed += subprocess.run([sys.executable, "-I", __file__, sys.argv[1], str(trade)]).returncode != 0
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
