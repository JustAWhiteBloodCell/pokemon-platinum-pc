"""The contest's flashes, its text mode and 267 before the stage (script-commands/200-299.md, The Contest Hall), from
the house state of script_commands.py, the test-bed script's 73 rewritten to `250 R C 0 0` and the case's commands,
then a cry. Checked:
- `267 E V` for E = 0-2 gives the +0x2E byte of the record 250 picked for record 3 - E (predicted as in
  script_contest_entrants.py), and for E = 3 (the player) 1;
- `273 E` then 274: the cry comes 2 x the sum of the delays of the rank's list for the entrant's flash bit (bit 14 of
  its record's flags; 0 for the player), + 12 for each delay, + 2 frames after 273, and one more at rank 3.
usage: run.sh script_contest_shows.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
import script_contest_entrants as ce  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from script_commands import words  # noqa: E402

PLACES = 0x40E0
DELAYS = {0: ([20, 20], [15, 25]), 1: ([10, 10, 30], [15, 15, 15]), 2: ([10, 8, 20, 28], [15, 15, 8, 8]),
          3: ([8, 8, 8, 8, 30], [15, 15, 8, 8, 20])}


def rows(rom_path: str) -> list[bytes]:
    rom = Rom(Path(rom_path).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    data = Narc(rom.file(ids["contest/data/contest_data.narc"])).member(0)
    return [data[i:i + ce.RECORD] for i in range(0, len(data) - ce.RECORD + 1, ce.RECORD)]


def ran(nds: Nds, rank: int, tail: bytes, frames=600) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = words(250, rank, 0, 0, 0) + tail + words(76, 0x8004, 0, 2)
    frame, log = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def on_draw(addr, size):
        log.setdefault("reseed", nds.u32(ce.LCRNG))

    hooks = {sc.handler(nds, 73): on73, ce.DRAW: on_draw,
             sc.handler(nds, 273): lambda a, n: log.setdefault(273, frame[0]),
             sc.CRY: lambda a, n: log.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in log:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    log["places"] = [nds.u16(sc.variable(PLACES + e)) for e in range(4)]
    return log


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    table = ce.records(sys.argv[1])
    raw = rows(sys.argv[1])
    failed = False

    def check(ok: bool, what: str) -> None:
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}", flush=True)

    for rank in range(4):
        tail = b"".join(words(267, e, PLACES + e) for e in range(4))
        log = ran(nds, rank, tail)
        picked = ce.predicted(table, log["reseed"], rank, 0, 0, False)
        # The picker's rows, to read +0x2E.
        seed = log["reseed"]

        def draw() -> int:
            nonlocal seed
            seed = (seed * 0x41C64E6D + 0x6073) & 0xFFFFFFFF
            return seed >> 16
        draw()
        draw()
        left = [i for i, r in enumerate(table) if ce.passes(r[1], rank, 0, 0, False)]
        rows_by_look = []
        while len(rows_by_look) < 3:
            rows_by_look.append(left.pop(draw() % len(left)))
        want = [raw[rows_by_look[2 - e]][0x2E] for e in range(3)] + [1]
        check(log["places"] == want and [table[i][0] for i in rows_by_look] == picked,
              f"rank {rank}: 267 gave {log['places']}, predicted {want}")
        for e in range(4):
            bit = 0 if e == 3 else table[rows_by_look[2 - e]][1] >> 14 & 1
            log = ran(nds, rank, words(273, e, 274))
            got = log["cry"] - log[273] if "cry" in log else None
            want = 2 * sum(DELAYS[rank][bit]) + 12 * len(DELAYS[rank][bit]) + 2 + (rank == 3)
            check(got == want, f"rank {rank}, entrant {e} (bit {bit}): 273 to the cry {got} frames, {want} predicted")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
