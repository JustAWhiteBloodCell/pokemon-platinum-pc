"""Command 485, a game record counted (game-scripts.md, Command 485), from the house state of script_commands.py: as
the test-bed script's 73 starts, a record may be set (decrypted, changed and encrypted again as card_picture.py does)
and her script after 73 is rewritten to the case's 485s, a cry and 2; the record is read as the cry comes. Checked,
each from a fresh load:
- record 0x73 (u16) from 0 gives 1, and two 485s on 0x31 (u32) from 5 give 7;
- record 0x31 stops at 999,999: from 999,998, 999,999 and 0xFFFFFFFE it becomes 999,999; so does 0x46;
- records 0x3A and 1 go past it: 0x3A stays 999,999,999 from 999,999,999, and 1 goes from 999,999 to 1,000,000;
- records 0x73, 0x74 and 0x75 stop at 9,999: from 9,998 0x73 becomes 9,999, and from 9,999, 0xFFFE and 0xFFFF it
  becomes 9,999;
- the cry comes in the command's frame.
About 1 min. usage: run.sh script_records.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import card_picture as cp  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WIDE = 0x47


def record(nds: Nds, rid: int) -> int:
    section = bytearray(nds.read(cp.BLOCK0 + cp.RECORDS, cp.RECORDS_SIZE))
    cp.crypt(section, struct.unpack_from("<I", section, 0x1B8)[0])
    if rid < WIDE:
        return struct.unpack_from("<I", section, 4 * rid)[0]
    return struct.unpack_from("<H", section, 0x11C + 2 * (rid - WIDE))[0]


def ran(nds: Nds, rid: int, start: int | None, times: int = 1) -> dict:
    """Record `rid` set to `start` (None: as found), then `times` 485s on it: the record at the cry, and the frames."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        if start is not None:
            cp.set_record(nds, rid, start)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(*([485, rid] * times), 76, 0x800C, 0, 2))

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["after"] = record(nds, rid)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry, sc.handler(nds, 485): lambda a, n: got.setdefault("485", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(10):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    cases = [
        ("0x73 from 0", 0x73, 0, 1, 1),
        ("0x31 twice from 5", 0x31, 5, 2, 7),
        ("0x31 from 999,998", 0x31, 999_998, 1, 999_999),
        ("0x31 from 999,999", 0x31, 999_999, 1, 999_999),
        ("0x31 from 0xFFFFFFFE", 0x31, 0xFFFFFFFE, 1, 999_999),
        ("0x46 from 999,999,999", 0x46, 999_999_999, 1, 999_999),
        ("0x3A from 999,999,999", 0x3A, 999_999_999, 1, 999_999_999),
        ("1 from 999,999", 1, 999_999, 1, 1_000_000),
        ("0x73 from 9,998", 0x73, 9_998, 1, 9_999),
        ("0x73 from 0xFFFF", 0x73, 0xFFFF, 1, 9_999),
        ("0x74 from 0xFFFE", 0x74, 0xFFFE, 1, 9_999),
        ("0x75 from 9,999", 0x75, 9_999, 1, 9_999),
    ]
    for name, rid, start, times, want in cases:
        g = ran(nds, rid, start, times)
        check(name, g.get("after") == want and g.get("cry") == g.get("485"), g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
