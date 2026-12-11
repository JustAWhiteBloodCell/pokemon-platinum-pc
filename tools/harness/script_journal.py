"""Command 461 (script-commands/400-499.md, Command 461), from the house state of script_commands.py: as the test-bed script's 73 starts,
the test-bed script after it is rewritten to a chain of `461 k p a b c`, then a cry. 461 calls 0x0202B758 with an object, null
in this state (the field system's +0x9C; the call then writes nothing, and a lone 461 still goes on); here its first
argument is pointed at 0x40 zero bytes after the rewritten script's end, and the list it writes is the four words at
that object + 4. The words are read as each 461 starts and at the cry. Checked:
- kinds 16 and 17 write k, 18 writes k | p << 16 (as 19, 21-26 do), 36 writes k, each into the first empty word, and
  once all four are taken words 1-3 move down and the new one goes last;
- the same kind (and p) as the last word written again changes nothing; kinds 20 and 30 change nothing;
- the last three operands change nothing;
- the command after each 461 starts at the next even frame: 1 frame later after a 461 on an odd frame, 2 after one
  on an even frame.
Then, from the same state with no object pointed: 460 sets flag 0x963 and gives 461 an object (today's journal page in
save section 0x12, the explainer reads), into which 461 writes as before; without 460 the object is null.
About 1 min. usage: run.sh script_journal.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ADD_ENTRY = 0x0202B758
CHAIN = [(16, 0, 0, 0, 0), (16, 0, 0, 0, 0), (19, 5, 0, 0, 0), (19, 6, 0, 0, 0), (18, 7, 0, 0, 0), (36, 0, 0, 0, 0),
         (20, 0, 0, 0, 0), (30, 0, 0, 0, 0), (17, 0, 1, 2, 3)]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, starts, lists, obj = [0], [], [], []
    patch = b"".join(words(461, *c) for c in CHAIN) + words(76, 25, 0, 2)

    def on73(addr, size):
        at = nds.u32(nds.register("r0") + 8) + 2
        nds.write(at, patch)
        obj.append((at + len(patch) + 3) & ~3)
        nds.write(obj[0], bytes(0x40))

    def read():
        return list(struct.unpack("<4I", nds.read(obj[0] + 4, 16)))

    def on461(addr, size):
        starts.append(frame[0])
        lists.append(read())

    def adding(addr, size):
        nds.set_register("r0", obj[0])

    def cried(addr, size):
        if len(starts) == len(CHAIN) and len(lists) == len(CHAIN):
            lists.append(read())
            starts.append(frame[0])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 461): on461, ADD_ENTRY: adding, sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(lists) > len(CHAIN):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    after = lists[1:]
    print("    ", [[hex(w) for w in ws] if ws else None for ws in after], flush=True)
    a, b, c, d, e = 0x10, 0x50013, 0x60013, 0x70012, 0x24
    check("461 writes the list", after == [[a, 0, 0, 0], [a, 0, 0, 0], [a, b, 0, 0], [a, b, c, 0], [a, b, c, d],
                                          [b, c, d, e], [b, c, d, e], [b, c, d, e], [c, d, e, 0x11]], after)
    late = [y - x for x, y in zip(starts, starts[1:])]
    check("the next command starts at the next even frame", late == [2 - x % 2 for x in starts[:-1]] and
          len(set(x % 2 for x in starts)) == 2, (starts, late))
    for given in (False, True):
        seen = journal(nds, given)
        if given:
            check("after 460 the flag is set and 461 writes its page", seen["flag"] and seen["objects"] and
                  all(o != 0 for o in seen["objects"]) and seen["list"][:2] == [0x10, 0x50013], seen)
        else:
            check("without 460, 461's object is null", not seen["flag"] and seen["objects"] == [0, 0], seen)
    return 1 if failed else 0


JOURNAL_FLAG = 0x963


def journal(nds: Nds, given: bool) -> dict:
    """461 16 and 461 19 5 after the 73, with 460 before them when `given`; the object each 461 passes and, at the
    cry, flag 0x963 and the list at the object + 4."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    patch = (words(460) if given else b"") + words(461, 16, 0, 0, 0, 0) + words(461, 19, 5, 0, 0, 0) + words(76, 25, 0, 2)
    seen = {"objects": [], "flag": None, "list": None}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def adding(addr, size):
        seen["objects"].append(nds.register("r0"))

    def cried(addr, size):
        if seen["flag"] is None:
            at, bit = sc.flag(JOURNAL_FLAG)
            seen["flag"] = bool(nds.read(at, 1)[0] & bit)
            o = seen["objects"][-1] if seen["objects"] else 0
            seen["list"] = list(struct.unpack("<4I", nds.read(o + 4, 16))) if o else None

    hooks = {sc.handler(nds, 73): on73, ADD_ENTRY: adding, sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(60):
        if f == 4:
            nds.hold()
        nds.run(1)
        if seen["flag"] is not None:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return seen


if __name__ == "__main__":
    sys.exit(main())
