"""Commands 352, 353, 463, 464 and 465 (script-commands/300-399.md, Commands 352, 353, 463, 464 and 465), from the
house state of
script_commands.py: as the test-bed script's 73 starts, chosen flags are set (block 0 + 0x240 + n / 8, as
script_virus.py), and the test-bed script after 73 is rewritten to the case's command, 0x800C plus 1 and its cry, and
2 (0x800C at 0x1233 first, so a command that writes no variable cries 0x1234). The error routine (0x02022974) is
hooked. Checked, each from a fresh load:
- 463 1 sets flag 0x962, 463 0 clears it, `463 2 0x800C` reads it into 0x800C (1 or 0); 464 does the same with flag
  0x97A and 465 with 0x97B; no other of the four flags changes; 463 3 calls the error routine and changes nothing;
- `352 0x800C` reads flag 0x961 into 0x800C; 353 sets 0x961;
- each goes on in its own frame, the cry in the command's frame.
About 30 s. usage: run.sh script_moveflags.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FLAGS = sc.BLOCK + 0x240
ERROR = 0x02022974
WATCHED = (0x961, 0x962, 0x97A, 0x97B)


def ran(nds: Nds, command: int, patch: bytes, flags=()) -> tuple:
    """The cry's value less 1, frames from `command` to the cry, the watched flags at the cry, and any error."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        for n in flags:
            b = nds.read(FLAGS + n // 8, 1)[0]
            nds.write(FLAGS + n // 8, bytes([b | 1 << n % 8]))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, 0x800C, 0x1233) + patch +
                  words(38, 0x800C, 1) + words(76, 0x800C, 0) + words(2))

    def oncry(addr, size):
        got["cry"] = (nds.register("r0") - 1, frame[0],
                      [n for n in WATCHED if nds.read(FLAGS + n // 8, 1)[0] >> n % 8 & 1])

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry,
             sc.handler(nds, command): lambda a, n: got.setdefault("at", frame[0]),
             ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(12):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    v, at, on = got.get("cry", (None, None, None))
    return v, None if at is None or "at" not in got else at - got["at"], on, "error" in got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    mode = lambda c, b: words(c)[:2] + bytes([b])  # noqa: E731
    for command, n in ((463, 0x962), (464, 0x97A), (465, 0x97B)):
        check(f"{command} 1", ran(nds, command, mode(command, 1)), (0x1233, 0, [n], False))
        check(f"{command} 0", ran(nds, command, mode(command, 0), flags=WATCHED),
              (0x1233, 0, [f for f in WATCHED if f != n], False))
        check(f"{command} 2, set", ran(nds, command, mode(command, 2) + words(0x800C), flags=(n,)), (1, 0, [n], False))
        check(f"{command} 2, clear", ran(nds, command, mode(command, 2) + words(0x800C)), (0, 0, [], False))
    check("463 3", ran(nds, 463, mode(463, 3)), (0x1233, 0, [], True))
    check("352, set", ran(nds, 352, words(352, 0x800C), flags=(0x961,)), (1, 0, [0x961], False))
    check("352, clear", ran(nds, 352, words(352, 0x800C)), (0, 0, [], False))
    check("353", ran(nds, 353, words(353)), (0x1233, 0, [0x961], False))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
