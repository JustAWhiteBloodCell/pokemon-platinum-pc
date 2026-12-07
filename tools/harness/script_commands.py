#!/usr/bin/env python3
"""Confirms the meanings of script commands by changing memory and seeing the predicted effect
(docs/re/game-scripts.md, Variables and flags; Commands confirmed).

The script: the rival's mother's, in the rival's house (field_timing.py makes that state), started by walking to the
tile below her and pressing A. It opens with command 73 (operand 1500), then tests flag 0x90 (32, then 28 on equal),
compares variable 0x4095 with 1 (17, then 28 on greater or equal), and tests flags 0x6E and 0xEA, the second leading
to command 30 on flag 0x6E. Each case changes one thing and checks what the game's own routines are called with:

- the sound routine (ARM9 0x02005748) for command 73's operand;
- the flag test (0x020507F0) and the saved variable lookup (0x020508B8) for which tests run, so which branch was
  taken; the comparison (0x0203F808) for the values compared;
- her record's facing word for command 104, talked to from below, from her left and from her right;
- the text routine (overlay 5, 0x021DD444) and the drawn top screen for command 44's byte;
- which of 49, 52, 97 and the end run after the message, with A held through its pages and then not pressed, then
  pressed: 49 waits for the press. The flag words of the player's record and hers are logged at each, for bit 0x40;
- the box and those words with 52, or 97, replaced by an end in the script's copy in RAM: 52 closes the box, 97
  clears bit 0x40, and the player walks afterwards either way;
- 75 and 76 written into the test-bed script in RAM right after its 73 (in place of 96 and 104): the frame the next flag
  test comes with 75 waiting on the sound 73 started, on another number, or after 73 played 0; and what the cry
  routine (0x02005844) is given by 76;
- the gender byte of the player's profile (0x0227E230) flipped before talking: what 333 leaves for her compares and
  which message she shows; the player's name (the profile's start, 0x0227E218) changed, with 205's buffer as found
  and moved to 3: whether the drawn box follows the name; the same for 206 and the name at block 0 + 0x27E8, with
  206's buffer as found (1) and moved to 3;
- 228 written after its 73, then 76 on the same variable: what the cry routine is given, with the started script's
  number in the event's environment (0x022A64E0 in this state, the u16 at +0x0A) as found and changed as 228 starts;
- 20 1 written after its 73, then 76 25: the called script (her own again) is moved, at its 73, to a stub that cries
  54 and runs 21 (or not, or after a press of A): the order of the cries, the frames of 21 and of the caller's cry,
  and the environment's bytes +0x07 and +0x09;
- 685 written after its 73 with her local id (her record's +0x08, 0) and then 76 on its result: her record's word
  +0x14 set to 51 or 7 first, given directly or through a variable, with bit 0x02000000 set in her flag word, an id
  no one has, and the player's 255;
- 233 written after its 73, then 76 on its result, with the event's number set as 233 starts to name trainers whose
  record (trdata.narc, read from the ROM here) has a zero or a non-zero word at +0x10, through either base;
- 234 written after its 73 with trainers of four classes, given directly or through a variable: what the music routine
  (0x02004950) is given, against the class's entry in the table of (class, music) pairs at 0x020EC3E0, with the
  entry's music changed, and with its class changed so that no entry matches;
- 238 written after its 73, then 76 on its result: as found (no Pokémon) and with the routine that counts the party's
  Pokémon able to fight (0x02054A10) replaced by one that returns 0, 1, 2, 3 or 6;
- 229, 672 and 239 written after its 73 with chosen trainers, given directly or through a variable: the battle
  parameter block (the first argument of the trainer loader, 0x02079170) as it is loaded: its type word and the
  trainers at +0x1C, +0x20 and +0x24; and whether a cry written after 229 is heard;
- 236 and 237 written after its 73, then 76 on their result, with the environment's word +0x0C set to 0-5 as they
  start;
- the environment's byte +0x08 as the test-bed script's 44 starts and after 400 frames (waiting at 49), and with 51 written
  after its 73 (then a cry, to see that the script goes on), and 52 after 51;
- 231 and 232 written after its 73, then 76 on each of their three variables, with the event's number set as they
  start to a single trainer and a double one, through either base;
- 51 and 230 written after its 73 with trainers and message kinds given directly or through a variable: the string
  that the trainer-message routine (0x020792F8) fills (its third argument), against the entry of pl_msg bank 0x269
  that trtblofs.narc and trtbl.narc give for that trainer and kind, read from the ROM here;
- 54, then 56 with requests and 57, written after its 73, then a cry: the frames of each and of the cry, and the
  board's request byte (+0x13 of the board the routine at 0x021E1B40 is given), with messages and styles changed, the
  request marked served as 57 starts, and kept posted;
- 523 written after its 73, then a cry: her record's movement word (+0x14) and +0x30 after it, with her facing set to
  0-3 as it starts, and with the environment's pointer to the person talked to (+0x2C) cleared;
- a sign built and opened, then 59 or 58 writing a saved variable, then a cry, after its 73: the frames from a key's
  press to the cry, the variable, the player's facing and the board's bytes, for A, B, each direction, two at once, X
  and no key;
- 62 writing a saved variable, then a cry, after its 73, with keys pressed in turn: the frames from the last press to
  the cry, and the variable;
- 105 writing two saved variables after its 73, with the player's record +0x64 and +0x6C changed as it starts;
- 44 with her message 11, then 53 or 52, then a cry: the window flag and the box's tiles on background 3;
- 188 with its operands changed, then 189, then a cry, after its 73 (and each alone): the frames of each and of the cry,
  how long the fade's busy word stays set, and the master brightness at the end;
- 3 counting a saved variable down from 1, 2, 10 and 30, then a cry, after its 73, and with the variable written on the
  fifth frame: the variable each frame and the cry's frame.

Runs without the JIT (exec hooks need the interpreter), so the house state is loaded into that mode; every case starts
from the same load. Prints one line a case, exits 1 if any differs. About 15 s. usage: run.sh
tools/harness/script_commands.py ROM
"""
import hashlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from ndsfs import Narc, Rom  # noqa: E402
from check_text import read_bank  # noqa: E402
from field_timing import HOUSE, make_house  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

# The saved variables and flags (one block, found as the first argument of the lookups below in this state): variable
# 0x4000 + n at BLOCK + 2n, flag n at bit n % 8 of BLOCK + 0x240 + n / 8.
BLOCK = 0x0227EF5C
COMMAND_73, SOUND, FLAG_TEST, SAVED_VARIABLE, COMPARE = 0x020483F4, 0x02005748, 0x020507F0, 0x020508B8, 0x0203F808
# The field's own checks every frame, not the script's.
BACKGROUND_FLAGS = {0x961, 0x962, 0x967, 0x96D, 0x979}
BACKGROUND_VARIABLES = {0x4033, 0x4034, 0x403A, 0x404A}
TO_HER = "none:4,left:24,none:10,up:60,none:10"
TALK = "a:4,none:60"
# The people's records follow the player's, 0x128 bytes each: the test-bed person is the zone's person 0, so the next record.
# A record's flag word is at +0, its facing at +0x28, its tile x and z at +0x58 and +0x60.
PLAYER_RECORD, HER_RECORD = 0x022A1A18, 0x022A1B40
PLAYER, HER = PLAYER_RECORD + 0x28, HER_RECORD + 0x28
TEXT = 0x021DD444
# From below her, to the tile on her left facing right, and to the tile on her right facing left.
SIDES = [(TO_HER, 1), (TO_HER + ",left:16,none:10,up:16,none:10,right:3,none:10", 2),
         (TO_HER + ",right:16,none:10,up:16,none:10,left:3,none:10", 3)]


def handler(nds: Nds, command: int) -> int:
    return nds.u32(0x020EAC58 + 4 * command) & ~1


def after_message(nds: Nds) -> tuple[list, list, list]:
    """Commands 49, 52, 97 and 2 as they start, each with the player's and her flag words: while A is held through
    the message's pages, then over 300 frames with no press, then after one press."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    words = lambda: (nds.u32(PLAYER_RECORD), nds.u32(HER_RECORD))  # noqa: E731
    flags_before = words()
    names = {handler(nds, k): k for k in (49, 52, 97, 2)}
    log: list = []
    for a in names:
        nds.hook("exec", a, lambda addr, n: log.append((names[addr], words())))
    keys(nds, TALK)
    for _ in range(20):
        if log:
            break
        keys(nds, "a:60,none:4")
    paged = list(log)
    keys(nds, "none:300")
    waited = log[len(paged):]
    keys(nds, "a:4,none:60")
    pressed = log[len(paged) + len(waited):]
    for a in names:
        nds.hook("exec", a, None)
    after = ("after", words())
    return [("before", flags_before), *paged], waited, [*pressed, after]


def replaced(nds: Nds, command: int | None) -> tuple[int, tuple[int, int], bool]:
    """Talks to her with `command` (52 or 97, None for neither) replaced by an end in the script's copy in RAM, as
    49 starts. Holds A until the end runs, then waits. Returns the pixels of the top screen's bottom fifth that differ
    from before talking (the box), both flag words, and whether the player then walks down."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    nds.run(2, render=2)
    clear = nds.screens()
    order = {52: 0, 97: 2}

    def on49(addr, size):
        if command is not None:
            nds.w16(nds.u32(nds.register("r0") + 8) + order[command], 2)

    ended: list = []
    nds.hook("exec", handler(nds, 49), on49)
    nds.hook("exec", handler(nds, 2), lambda a, n: ended.append(1))
    keys(nds, TALK)
    for _ in range(20):
        if ended:
            break
        keys(nds, "a:60,none:4")
    nds.hook("exec", handler(nds, 49), None)
    nds.hook("exec", handler(nds, 2), None)
    keys(nds, "none:60")
    nds.run(2, render=2)
    shown, row = nds.screens(), 256 * 3
    box = sum(shown[y * row + x:y * row + x + 3] != clear[y * row + x:y * row + x + 3]
              for y in range(144, 192) for x in range(0, row, 3))
    words = (nds.u32(PLAYER_RECORD), nds.u32(HER_RECORD))
    z = nds.u32(PLAYER_RECORD + 0x60)
    keys(nds, "down:40,none:10")
    return box, words, nds.u32(PLAYER_RECORD + 0x60) > z


CRY = 0x02005844
GENDER, PROFILE = 0x0227E230, 0x0227E218
# The other name the save keeps: block 0 (RAM 0x0227E1B0 in this state, the profile at +0x68) + 0x27E8 (saves.md).
RIVAL = 0x0227E1B0 + 0x27E8


def gendered(nds: Nds, before=None, buffer=None, command=205) -> tuple[list[tuple], str]:
    """Talks to her: the comparisons after 333 and the messages shown, then a hash of the top screen two seconds on.
    `before(nds)` changes memory first; `buffer` replaces the byte of `command` (205 or 206) as its handler starts."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    if before:
        before(nds)
    log, after = [], [False]

    def on333(addr, size):
        after[0] = True

    def on205(addr, size):
        if buffer is not None:
            nds.write(nds.u32(nds.register("r0") + 8), bytes([buffer]))

    hooks = {handler(nds, 333): on333, handler(nds, command): on205,
             COMPARE: lambda a, n: after[0] and log.append(("compare", nds.register("r0"), nds.register("r1"))),
             TEXT: lambda a, n: log.append(("text", nds.register("r2")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    keys(nds, TALK)
    for a in hooks:
        nds.hook("exec", a, None)
    nds.run(120, render=2)
    s = nds.screens()
    return log, hashlib.sha1(s[:len(s) // 2]).hexdigest()


def patched(nds: Nds, patch: bytes, sound=None, before=None) -> list[tuple]:
    """Talks to her with `patch` written over the test-bed script right after 73's operand (and 73's operand set to `sound`),
    as 73's handler starts. A is held for 4 frames, then 400 frames run one by one. Returns, by frame: 75 starting, the
    script's flag tests, and the cry routine's two arguments."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    if before:
        before(nds)
    frame, log = [0], []

    def on73(addr, size):
        at = nds.u32(nds.register("r0") + 8)
        if sound is not None:
            nds.w16(at, sound)
        nds.write(at + 2, patch)

    hooks = {handler(nds, 73): on73, handler(nds, 75): lambda a, n: log.append(("75", frame[0])),
             FLAG_TEST: lambda a, n: log.append(("flag", frame[0], nds.register("r1"))),
             CRY: lambda a, n: log.append(("cry", nds.register("r0"), nds.register("r1")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return [e for e in log if not (e[0] == "flag" and e[2] in BACKGROUND_FLAGS)]


ENVIRONMENT = 0x022A64E0


def numbered(nds: Nds, number=None) -> tuple[int, list[int]]:
    """228 into 0x8004 then 76 on 0x8004, written after its 73: the environment's started script number as 228 starts
    (set to `number` first, if given) and what the cry routine is then given."""
    seen = []

    def on228(addr, size):
        if number is not None:
            nds.w16(ENVIRONMENT + 0x0A, number)
        seen.append(nds.u16(ENVIRONMENT + 0x0A))

    nds.hook("exec", handler(nds, 228), on228)
    log = patched(nds, words(228, 0x8004, 76, 0x8004, 0, 2))
    nds.hook("exec", handler(nds, 228), None)
    return seen[0] if seen else None, [e[1] for e in log if e[0] == "cry"]


def called(nds: Nds, stub: bytes, press=None) -> tuple[list[tuple], int]:
    """20 1 then 76 25 written after its 73; the called context, at its own 73, is sent to `stub` (written further
    on). A is pressed for 4 frames at frame `press`, if given. Returns, by frame, 20, 21 and the cries with the
    environment's bytes +0x07 and +0x09 as each starts, and +0x07 at the end."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    frame, log, first = [0], [], []

    def on73(addr, size):
        context = nds.register("r0")
        if not first:
            at = nds.u32(context + 8)
            first.append(at)
            nds.write(at + 2, words(20, 1, 76, 25, 0, 2))
            nds.write(at + 18, words(1500) + stub)
        else:
            nds.w32(context + 8, first[0] + 18)

    def mark(name, reg=None):
        return lambda a, n: log.append((name, frame[0], *([nds.register(reg)] if reg else []),
                                        nds.u8(ENVIRONMENT + 7), nds.u8(ENVIRONMENT + 9)))

    hooks = {handler(nds, 73): on73, handler(nds, 20): mark("20"), handler(nds, 21): mark("21"),
             CRY: mark("cry", "r0")}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(300):
        frame[0] = f
        if f == 4 or (press is not None and f == press + 4):
            nds.hold()
        if press is not None and f == press:
            nds.hold("a")
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return log, nds.u8(ENVIRONMENT + 7)


def movement(nds: Nds, who: int, word=51, before=None) -> list[int]:
    """685 0x8001 `who`, then 76 0x8001, with her record's +0x14 set to `word` first: what the cry routine gets."""
    def set_word(d):
        d.w32(HER_RECORD + 0x14, word)
        if before:
            before(d)
    log = patched(nds, words(685, 0x8001, who, 76, 0x8001, 0, 2), before=set_word)
    return [e[1] for e in log if e[0] == "cry"]


def trainer_kinds(rom_path: str) -> list[int]:
    """The word at +0x10 of each trainer's record, from the ROM."""
    rom = Rom(Path(rom_path).read_bytes())
    narc = Narc(rom.file({p: i for i, p in rom.names.items()}["poketool/trainer/trdata.narc"]))
    return [struct.unpack_from("<I", narc.member(i), 0x10)[0] for i in range(narc.count)]


def doubled(nds: Nds, number: int) -> list[int]:
    """233 0x8004 then 76 0x8004 written after its 73, with the event's number set to `number` as 233 starts."""
    nds.hook("exec", handler(nds, 233), lambda a, n: nds.w16(ENVIRONMENT + 0x0A, number))
    log = patched(nds, words(233, 0x8004, 76, 0x8004, 0, 2))
    nds.hook("exec", handler(nds, 233), None)
    return [e[1] for e in log if e[0] == "cry"]


MUSIC, MUSIC_TABLE, MUSIC_PAIRS, FIGHTERS = 0x02004950, 0x020EC3E0, 79, 0x02054A10


def music(nds: Nds, patch: bytes, before=None) -> list[int]:
    """`patch` (with a 234) written after its 73: what the music routine is given."""
    calls = []
    nds.hook("exec", MUSIC, lambda a, n: calls.append(nds.register("r0")))
    patched(nds, patch, before=before)
    nds.hook("exec", MUSIC, None)
    return calls


def music_slot(nds: Nds, cls: int) -> int:
    """The address of the music table's pair for a trainer class."""
    return next(MUSIC_TABLE + 4 * i for i in range(MUSIC_PAIRS) if nds.u16(MUSIC_TABLE + 4 * i) == cls)


def fighters(n: int):
    """Replaces the count of the party's Pokémon able to fight by `return n` (Thumb: mov r0, #n; bx lr)."""
    return lambda nds: nds.write(FIGHTERS, words(0x2000 | n, 0x4770))


TRAINER_LOADER = 0x02079170


def battle(nds: Nds, patch: bytes) -> list[tuple]:
    """`patch` (with a battle start) written after its 73: the parameter block's type word and trainers at +0x1C,
    +0x20, +0x24 as the trainer loader starts, and the cries heard."""
    seen = []

    def onload(addr, size):
        p = nds.register("r0")
        seen.append((nds.u32(p), nds.u32(p + 0x1C), nds.u32(p + 0x20), nds.u32(p + 0x24)))

    nds.hook("exec", TRAINER_LOADER, onload)
    log = patched(nds, patch)
    nds.hook("exec", TRAINER_LOADER, None)
    return seen + [e[1:] for e in log if e[0] == "cry"]


def outcome(nds: Nds, command: int, result: int) -> list[int]:
    """`command` 0x8004 then 76 0x8004 after its 73, with the environment's word +0x0C set to `result` first."""
    nds.hook("exec", handler(nds, command), lambda a, n: nds.w32(ENVIRONMENT + 0x0C, result))
    log = patched(nds, words(command, 0x8004, 76, 0x8004, 0, 2))
    nds.hook("exec", handler(nds, command), None)
    return [e[1] for e in log if e[0] == "cry"]


TRAINER_TEXT, TRAINER_BANK = 0x020792F8, 0x269


def window(nds: Nds, patch: bytes | None) -> tuple[list, int, list]:
    """The environment's +0x08 as 44, 49, 51 and 52 start, after 400 frames, and the cries, with `patch` written after
    its 73 (none: the test-bed script as it is)."""
    seen = []
    hooks = {handler(nds, c): (lambda a, n, c=c: seen.append((c, nds.u8(ENVIRONMENT + 8)))) for c in (44, 49, 51, 52)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    log = patched(nds, patch) if patch else talk(nds)
    for a in hooks:
        nds.hook("exec", a, None)
    return seen, nds.u8(ENVIRONMENT + 8), [e[1] for e in log if e[0] == "cry"]


def kinds_for(nds: Nds, command: int, number: int) -> list[int]:
    """`command` 0x8004 0x8005 0x8006, then 76 on each, with the event's number set to `number` as it starts."""
    nds.hook("exec", handler(nds, command), lambda a, n: nds.w16(ENVIRONMENT + 0x0A, number))
    log = patched(nds, words(command, 0x8004, 0x8005, 0x8006, 76, 0x8004, 0, 76, 0x8005, 0, 76, 0x8006, 0, 2))
    nds.hook("exec", handler(nds, command), None)
    return [e[1] for e in log if e[0] == "cry"]


def trainer_line(rom_path: str, trainer: int, kind: int) -> int | None:
    """The entry of bank 0x269 for a trainer's message kind: trtblofs gives the byte offset of the trainer's first
    (trainer, kind) pair in trtbl; the pairs that follow for the same trainer are searched for the kind."""
    rom = Rom(Path(rom_path).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    ofs = Narc(rom.file(ids["poketool/trmsg/trtblofs.narc"])).member(0)
    tbl = Narc(rom.file(ids["poketool/trmsg/trtbl.narc"])).member(0)
    i = struct.unpack_from("<H", ofs, 2 * trainer)[0] // 4
    while 4 * i + 4 <= len(tbl):
        t, k = struct.unpack_from("<HH", tbl, 4 * i)
        if t != trainer:
            return None
        if k == kind:
            return i
        i += 1
    return None


def trainer_text(nds: Nds, patch: bytes) -> list[int]:
    """`patch` (with a 230) after its 73: the code words of the string the trainer-message routine fills."""
    out = []
    nds.hook("exec", TRAINER_TEXT, lambda a, n: out.append(nds.register("r2")))
    patched(nds, patch)
    nds.hook("exec", TRAINER_TEXT, None)
    if not out:
        return []
    length = nds.u16(out[0] + 2)  # the string's header: capacity, length, a marker; the code words from +8
    return list(struct.unpack(f"<{length}H", nds.read(out[0] + 8, 2 * length)))


BOARD_REQUEST = 0x021E1B40


def board(nds: Nds, patch: bytes, served=None, posted=None) -> tuple[list, list]:
    """`patch` after its 73, frame by frame for 90 frames: when 54, 56, 57 and the cry run, and each change of the
    board's bytes +0x10-0x13. `served` is written to the request byte as 57 starts; `posted` from frame 11 on."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    frame, log, at = [0], [], [None]

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def on57(addr, size):
        log.append((57, frame[0]))
        if served is not None and at[0]:
            nds.write(at[0] + 0x13, bytes([served]))

    hooks = {handler(nds, 73): on73, CRY: lambda a, n: log.append(("cry", frame[0])),
             BOARD_REQUEST: lambda a, n: at.__setitem__(0, nds.register("r0")), handler(nds, 57): on57,
             handler(nds, 54): lambda a, n: log.append((54, frame[0])),
             handler(nds, 56): lambda a, n: log.append((56, frame[0]))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    rows, last = [], None
    for f in range(90):
        frame[0] = f
        if f == 4:
            nds.hold()
        if posted is not None and at[0] and f >= 11:
            nds.write(at[0] + 0x13, bytes([posted]))
        nds.run(1)
        if at[0]:
            row = tuple(nds.read(at[0] + 0x10, 4))
            if row != last:
                rows.append((f, row[2], row[3]))
                last = row
    for a in hooks:
        nds.hook("exec", a, None)
    return log, rows


def settled(nds: Nds, facing=None, talked=None, command=523) -> tuple[int, int, list]:
    """`command` (523, or 0 for none) then 76 25 after its 73: her movement word and +0x30 after it, and the cries.
    `facing` is written to her record and `talked` to the environment's pointer to the person talked to as 523
    starts."""
    def on523(addr, size):
        if facing is not None:
            nds.write(HER_RECORD + 0x28, struct.pack("<I", facing))
        if talked is not None:
            nds.write(ENVIRONMENT + 0x2C, struct.pack("<I", talked))

    nds.hook("exec", handler(nds, 523), on523)
    log = patched(nds, words(*([command] if command else []), 76, 25, 0, 2))
    nds.hook("exec", handler(nds, 523), None)
    return nds.u32(HER_RECORD + 0x14), nds.u32(HER_RECORD + 0x30), [e[1] for e in log if e[0] == "cry"]


LEFT_SIGN = 0x4080


def left_sign(nds: Nds, wait: bytes, key: str | None, at=30) -> tuple:
    """A sign built and opened (54, 56 3, 57), then `wait` (58 or 59 with its operands, writing LEFT_SIGN), then a
    cry, after its 73. `key` is held for 2 frames from `at` frames after the wait starts. Returns the frames from the
    key's press to the cry (None for no cry in 300 frames), the variable, the player's facing at the cry, and whether
    the board's bytes +0x10-0x13 stayed as they were when the wait started."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    command = struct.unpack_from("<H", wait)[0]
    nds.write(variable(LEFT_SIGN), words(0xFFFF))
    frame, seen = [0], {}

    def on73(addr, size):
        patch = words(54) + bytes([3, 0]) + words(0, 0x800C, 56) + bytes([3]) + words(57) + wait + words(76, 25, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {handler(nds, 73): on73, BOARD_REQUEST: lambda a, n: seen.setdefault("board", nds.register("r0")),
             handler(nds, command): lambda a, n: seen.setdefault("wait", frame[0]),
             CRY: lambda a, n: seen.setdefault("cry", (frame[0], nds.u32(PLAYER)))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    pressed, bytes_at = None, None
    for f in range(600):
        frame[0] = f
        if f == 4:
            nds.hold()
        if "wait" in seen and bytes_at is None:
            bytes_at = nds.read(seen["board"] + 0x10, 4)
        if key and "wait" in seen and f == seen["wait"] + at:
            pressed = f
            nds.hold(*key.split("+"))
        if pressed is not None and f == pressed + 2:
            nds.hold()
        nds.run(1)
        if "cry" in seen or ("wait" in seen and f > seen["wait"] + at + 300):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    cry = seen.get("cry")
    still = bytes_at is not None and nds.read(seen["board"] + 0x10, 4) == bytes_at
    return (cry[0] - (pressed if pressed is not None else seen["wait"]) if cry else None,
            nds.u16(variable(LEFT_SIGN)), cry[1] if cry else nds.u32(PLAYER), still)


def answered(nds: Nds, presses: list[str], gap=12) -> tuple:
    """62 writing LEFT_SIGN, then a cry, after its 73. Each key of `presses` is held for 2 frames, `gap` frames apart,
    from 30 frames after 62 starts. Returns the frames from the last press to the cry (None for no cry 300 frames
    after it) and the variable."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    nds.write(variable(LEFT_SIGN), words(0xFFFF))
    frame, seen = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(62, LEFT_SIGN, 76, 25, 0, 2))

    hooks = {handler(nds, 73): on73, handler(nds, 62): lambda a, n: seen.setdefault("wait", frame[0]),
             CRY: lambda a, n: seen.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    at = {}
    for f in range(900):
        frame[0] = f
        if f == 4:
            nds.hold()
        if "wait" in seen and not at:
            at = {seen["wait"] + 30 + gap * i: k for i, k in enumerate(presses)}
        if f in at:
            nds.hold(*at[f].split("+"))
        if any(f == p + 2 for p in at):
            nds.hold()
        nds.run(1)
        last = max(at) if at else (seen["wait"] + 30 if "wait" in seen else None)
        if "cry" in seen or (last is not None and f > last + 300):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return (seen["cry"] - max(at) if "cry" in seen and at else seen.get("cry")), nds.u16(variable(LEFT_SIGN))


def player_tile(nds: Nds, at=None) -> tuple[list, int, int]:
    """105 writing LEFT_SIGN and the next variable, then a cry, after its 73: the player's record at +0x58, +0x60,
    +0x64, +0x6C as 105 starts, and the two variables. `at` (x, z) is written to +0x64 and +0x6C as it starts."""
    seen = []

    def on105(addr, size):
        seen.extend(nds.u32(PLAYER_RECORD + o) for o in (0x58, 0x60, 0x64, 0x6C))
        if at:
            nds.write(PLAYER_RECORD + 0x64, struct.pack("<I", at[0]))
            nds.write(PLAYER_RECORD + 0x6C, struct.pack("<I", at[1]))

    nds.hook("exec", handler(nds, 105), on105)
    patched(nds, words(105, LEFT_SIGN, LEFT_SIGN + 1, 76, 25, 0, 2))
    nds.hook("exec", handler(nds, 105), None)
    return seen, nds.u16(variable(LEFT_SIGN)), nds.u16(variable(LEFT_SIGN + 1))


def box_tiles(nds: Nds) -> int:
    """How many tilemap entries of the main engine's background 3, rows 17-23, are not blank."""
    dispcnt, bg3 = nds.u32(0x04000000), nds.u16(0x0400000E)
    screen = 0x06000000 + (bg3 >> 8 & 31) * 0x800 + (dispcnt >> 27 & 7) * 0x10000
    return sum(1 for r in range(17, 24) for c in range(32) if nds.u16(screen + 2 * (32 * r + c)) & 0x3FF)


def closed(nds: Nds, command: int) -> tuple[list, int, int, list]:
    """44 with her message 11, then `command` (52 or 53), then a cry, after its 73: the environment's +0x08 and the
    box's tiles as each of them starts, and both 400 frames on, and the cries."""
    seen = []
    hooks = {handler(nds, c): (lambda a, n, c=c: seen.append((c, nds.u8(ENVIRONMENT + 8), box_tiles(nds))))
             for c in (44, command, 76)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    log = patched(nds, words(44) + bytes([11]) + words(command, 76, 25, 0, 2))
    for a in hooks:
        nds.hook("exec", a, None)
    return seen, nds.u8(ENVIRONMENT + 8), box_tiles(nds), [e[1] for e in log if e[0] == "cry"]


def counted(nds: Nds, frames: int, cut=None) -> tuple[int | None, list[int]]:
    """3 counting LEFT_SIGN down from `frames`, then a cry, after its 73: the frames from 3 to the cry, and the
    variable after each frame up to it. `cut` (frame, value) writes the variable on that frame after 3."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    frame, seen = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(3, frames, LEFT_SIGN, 76, 25, 0, 2))

    hooks = {handler(nds, 73): on73, handler(nds, 3): lambda a, n: seen.setdefault(3, frame[0]),
             CRY: lambda a, n: seen.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    values = []
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        if cut and 3 in seen and f == seen[3] + cut[0]:
            nds.write(variable(LEFT_SIGN), words(cut[1]))
        nds.run(1)
        if 3 in seen:
            values.append(nds.u16(variable(LEFT_SIGN)))
        if "cry" in seen:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return (seen["cry"] - seen[3] if "cry" in seen else None), values


FADE_BUSY = 0x021BF5B4 + 0xC


def fade(nds: Nds, patch: bytes) -> tuple[dict, int | None, int]:
    """`patch` (188 and 189, or one of them, then a cry) after its 73: the frames of 189 and the cry after the first of
    them, the last frame the fade's busy word (FADE_BUSY) is set, and the main engine's master brightness at the cry."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    frame, seen = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {handler(nds, 73): on73, handler(nds, 188): lambda a, n: seen.setdefault(188, frame[0]),
             handler(nds, 189): lambda a, n: seen.setdefault(189, frame[0]),
             CRY: lambda a, n: seen.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    busy = None
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if (188 in seen or 189 in seen) and nds.u16(FADE_BUSY):
            busy = f
        if "cry" in seen:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = min(v for k, v in seen.items() if k != "cry")
    return ({k: v - start for k, v in seen.items()}, busy - start if busy is not None else None,
            nds.u32(0x0400006C) & 0xFFFF)


def sign(message: int, style: int, *requests: int) -> bytes:
    out = words(54) + bytes([message, style]) + words(0, 0x800C)
    for r in requests:
        out += words(56) + bytes([r]) + words(57)
    return out + words(76, 25, 0, 2)


def words(*halves: int) -> bytes:
    return struct.pack("<" + "H" * len(halves), *halves)


def resumes(log: list[tuple]) -> int | None:
    """The frame of the first flag test after 75 started, or None."""
    return next((e[1] for e in log if e[0] == "flag"), None) if log and log[0][0] == "75" else None


def message(nds: Nds, byte=None) -> tuple[list[int], str]:
    """Talks to her, with command 44's byte replaced as its handler starts; the text routine's third argument each
    time it runs, and a hash of the top screen two seconds later."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    h44, got = handler(nds, 44), []

    def on44(addr, size):
        if byte is not None:
            nds.write(nds.u32(nds.register("r0") + 8), bytes([byte]))

    nds.hook("exec", h44, on44)
    nds.hook("exec", TEXT, lambda a, n: got.append(nds.register("r2")))
    keys(nds, TALK)
    nds.hook("exec", h44, None)
    nds.hook("exec", TEXT, None)
    nds.run(120, render=2)
    s = nds.screens()
    return got, hashlib.sha1(s[:len(s) // 2]).hexdigest()


def variable(n: int) -> int:
    return BLOCK + 2 * (n - 0x4000)


def flag(n: int) -> tuple[int, int]:
    return BLOCK + 0x240 + n // 8, 1 << (n % 8)


def keys(nds: Nds, spec: str) -> None:
    for part in spec.split(","):
        key, frames = part.split(":")
        if key == "none":
            nds.hold()
        else:
            nds.hold(*key.split("+"))
        nds.run(int(frames))


def talk(nds: Nds, before=None, operand=None) -> list[tuple]:
    """The calls the script makes, from command 73 on. `before(nds)` changes memory before A is pressed; `operand`
    replaces command 73's operand in the loaded script, at the moment its handler starts."""
    nds.load(str(HOUSE))
    keys(nds, TO_HER)
    if before:
        before(nds)
    log, started = [], [False]

    def on73(addr, size):
        started[0] = True
        log.append(("73",))
        if operand is not None:
            # The context's word at +8 is the script position: here, command 73's operand.
            nds.w16(nds.u32(nds.register("r0") + 8), operand)

    def call(name, regs):
        def f(addr, size):
            if started[0]:
                log.append((name, *(nds.register(r) for r in regs)))
        return f

    nds.hook("exec", COMMAND_73, on73)
    nds.hook("exec", SOUND, call("sound", ["r0"]))
    nds.hook("exec", FLAG_TEST, call("flag", ["r1"]))
    nds.hook("exec", SAVED_VARIABLE, call("variable", ["r1"]))
    nds.hook("exec", COMPARE, call("compare", ["r0", "r1"]))
    keys(nds, TALK)
    for a in (COMMAND_73, SOUND, FLAG_TEST, SAVED_VARIABLE, COMPARE):
        nds.hook("exec", a, None)
    return [e for e in log if not (e[0] == "flag" and e[1] in BACKGROUND_FLAGS)
            and not (e[0] == "variable" and e[1] in BACKGROUND_VARIABLES)]


def set_flag(n: int):
    def f(nds: Nds):
        at, bit = flag(n)
        nds.write(at, bytes([nds.u8(at) | bit]))
    return f


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    if not HOUSE.exists():
        make_house(Nds(sys.argv[1], battery=ROOT / ".harness/battery/field_timing"))
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    base = talk(nds)
    check("as found", base[:8] == [("73",), ("sound", 1500), ("flag", 0x90), ("variable", 0x4095), ("compare", 0, 1),
                                   ("flag", 0x6E), ("flag", 0xEA), ("compare", 0, 0)], base[:8])
    # 73: the operand is what the sound routine is called with; an operand naming a variable passes its value.
    got = talk(nds, operand=1501)
    check("73 passes its number", got[1] == ("sound", 1501), got[:2])
    got = talk(nds, before=lambda d: d.w16(variable(0x4095), 1502), operand=0x4095)
    check("73 looks a variable up", got[1:3] == [("variable", 0x4095), ("sound", 1502)], got[:3])
    # 32 then 28 on equal: with flag 0x90 set the script jumps away, and no later test runs.
    got = talk(nds, before=set_flag(0x90))
    check("32 tests a flag, 28 jumps on it", got[2:] == [("flag", 0x90)], got[2:6])
    # 17 then 28 on greater or equal: variable 0x4095 at 1 compares equal with 1, and the script jumps past the tests.
    got = talk(nds, before=lambda d: d.w16(variable(0x4095), 1))
    check("17 compares a variable, 28 on >=", got[2:5] == [("flag", 0x90), ("variable", 0x4095), ("compare", 1, 1)]
          and ("flag", 0x6E) not in got, got[2:6])
    # 30: with flag 0xEA set, the branch that sets flag 0x6E runs; the flag is clear as found.
    at, bit = flag(0x6E)
    talk(nds)
    before = nds.u8(at) & bit
    talk(nds, before=set_flag(0xEA))
    after = nds.u8(at) & bit
    check("30 sets a flag", not before and after, f"flag 0x6E {bool(before)} -> {bool(after)}")
    # 104: she faces down (1) as placed; talked to, she turns toward the player, whichever side the player stands.
    for path, want in SIDES:
        nds.load(str(HOUSE))
        keys(nds, path)
        placed, tile = nds.u32(HER), (nds.u32(HER_RECORD + 0x58), nds.u32(HER_RECORD + 0x60))
        keys(nds, TALK)
        check(f"104 turns her to the player ({want})", placed == 1 and tile == (4, 6) and nds.u32(HER) == want,
              f"player at {nds.u32(PLAYER_RECORD + 0x58)},{nds.u32(PLAYER_RECORD + 0x60)}: her facing {placed} -> "
              f"{nds.u32(HER)}")
    # 44: its byte is the message the text routine is given, and the box drawn follows it.
    found, again, two, three = message(nds), message(nds), message(nds, 2), message(nds, 3)
    check("44 passes its byte to the text routine", found[0] == [0] and two[0] == [2] and three[0] == [3],
          [found[0], two[0], three[0]])
    check("44: the drawn message follows the byte", found[1] == again[1] and len({found[1], two[1], three[1]}) == 3,
          [h[:8] for h in (found[1], again[1], two[1], three[1])])
    # 49 starts once the message is out and waits for A; 52, 97 and the end run on the press. Bit 0x40 of both
    # records' flag words is set from 96 on, still set as 97 starts, and clear when the end runs.
    paged, waited, pressed = after_message(nds)
    check("49 waits for A, then 52, 97 and the end", [e[0] for e in paged[1:]] == [49] and waited == []
          and [e[0] for e in pressed[:-1]] == [52, 97, 2], [paged, waited, pressed])
    frozen = lambda e: e[1][0] & 0x40 and e[1][1] & 0x40  # noqa: E731
    check("96 sets bit 0x40 on the player's and her records; clear after 97",
          not paged[0][1][0] & 0x40 and not paged[0][1][1] & 0x40 and all(frozen(e) for e in paged[1:] + pressed[:2])
          and not pressed[-1][1][0] & 0x40 and not pressed[-1][1][1] & 0x40,
          [(e[0], hex(e[1][0]), hex(e[1][1])) for e in paged + pressed])
    # 52 closes the box and 97 clears the bits: replaced by an end, each leaves its own undone and only that.
    whole, no52, no97 = replaced(nds, None), replaced(nds, 52), replaced(nds, 97)
    check("52 closes the box", whole[0] == 0 and no52[0] > 5000 and no97[0] == 0, [whole[0], no52[0], no97[0]])
    check("97 clears bit 0x40 on both records", not (whole[1][0] | whole[1][1]) & 0x40
          and all(w & 0x40 for w in no97[1] + no52[1]), [[hex(w) for w in c[1]] for c in (whole, no52, no97)])
    check("the bit does not hold the player once the script is over", whole[2] and no52[2] and no97[2],
          [whole[2], no52[2], no97[2]])
    # 75 waits until the sound player of its number is quiet: after 73 1500, 75 1500 holds the script longer than
    # 75 on another number, or than after 73 played 0; a variable naming 1500 waits as 1500 does.
    playing = resumes(patched(nds, words(75, 1500)))
    named = resumes(patched(nds, words(75, 0x4095), before=lambda d: d.w16(variable(0x4095), 1500)))
    other = resumes(patched(nds, words(75, 1539)))
    silent = resumes(patched(nds, words(75, 1500), sound=0))
    check("75 waits for the sound 73 started", None not in (playing, named, other, silent) and playing == named
          and playing >= other + 8 and other == silent, [playing, named, other, silent])
    # 76 gives the cry routine the species (looked up) and 0, whatever its second operand.
    cries = [patched(nds, words(76, 25, 0, 2)), patched(nds, words(76, 25, 7, 2)),
             patched(nds, words(76, 0x4095, 0, 2), before=lambda d: d.w16(variable(0x4095), 54))]
    got = [[e[1:] for e in c if e[0] == "cry"] for c in cries]
    check("76 plays a species' cry, its second operand unused", got == [[(25, 0)], [(25, 0)], [(54, 0)]], got)
    # 333 puts the profile's gender byte into 0x800C: as found 0 (she compares 0 with 0 and shows message 0);
    # flipped, 1 (1 with 0, then 1 with 1, and message 1).
    flip = lambda d: d.write(GENDER, bytes([d.u8(GENDER) ^ 1]))  # noqa: E731
    found, flipped = gendered(nds)[0], gendered(nds, before=flip)[0]
    check("333 gives the gender byte", found == [("compare", 0, 0), ("text", 0)]
          and flipped == [("compare", 1, 0), ("compare", 1, 1), ("text", 1)], [found, flipped])
    # 205 puts the player's name into its buffer: with 205 on buffer 0 (as found) the box follows the name; moved to
    # buffer 3, it does not.
    rename = lambda d: d.w16(PROFILE, d.u16(PROFILE) + 1)  # noqa: E731
    named = [gendered(nds)[1], gendered(nds, before=rename)[1]]
    moved = [gendered(nds, buffer=3)[1], gendered(nds, before=rename, buffer=3)[1]]
    check("205 puts the player's name in its buffer", named[0] != named[1] and moved[0] == moved[1]
          and moved[0] != named[0], [h[:8] for h in named + moved])
    # 206 puts the save's other name (block 0 + 0x27E8, the rival's) into its buffer: with 206 on buffer 1 (as found)
    # the box follows that name; moved to buffer 3, it does not.
    rename = lambda d: d.w16(RIVAL, d.u16(RIVAL) + 1)  # noqa: E731
    named = [gendered(nds)[1], gendered(nds, before=rename)[1]]
    moved = [gendered(nds, buffer=3, command=206)[1], gendered(nds, before=rename, buffer=3, command=206)[1]]
    check("206 puts the rival's name in its buffer", named[0] != named[1] and moved[0] == moved[1]
          and moved[0] != named[0], [h[:8] for h in named + moved])
    # 228 puts the number the event was started with, less 2999 (less 4999 from 5000 on), into its variable: her
    # script is number 1, so 1 - 2999 in 16 bits; changed as 228 starts, the result moves with it.
    got = [numbered(nds)] + [numbered(nds, n) for n in (3005, 4999, 5000, 6000)]
    check("228 gives the started script's number less 2999, or less 4999 from 5000",
          got == [(1, [(1 - 2999) & 0xFFFF]), (3005, [6]), (4999, [2000]), (5000, [1]), (6000, [1001])], got)
    # 20 starts the script it names, which runs at once, sets +0x07 to 1 and counts a second context in +0x09; the
    # caller goes on only after the called script runs 21 (+0x07 back to 0), never if it ends without one, and some
    # frames after the 21.
    ended, _ = called(nds, words(76, 54, 0, 21, 2))
    unended, flag_left = called(nds, words(76, 54, 0, 2))
    check("20 runs the script it names, and waits for its 21", [e[0] for e in ended] == ["20", "cry", "21", "cry"]
          and ended[0][2:] == (0, 1) and ended[1][2:] == (54, 1, 2)
          and ended[3][2:] == (25, 0, 1) and [e[0] for e in unended] == ["20", "cry"] and flag_left == 1,
          [ended, unended, flag_left])
    gaps = []
    for k in (30, 31):
        log = called(nds, words(76, 54, 0, 49, 21, 2), press=k)[0]
        at = {e[0]: e[1] for e in log if e[0] == "21"}
        resumed = [e[1] for e in log if e[0] == "cry" and e[2] == 25]
        gaps.append((at.get("21"), resumed[0] - at["21"] if resumed and "21" in at else None))
    check("20: the caller goes on 4 frames after the 21", [g[1] for g in gaps] == [4, 4], gaps)
    # 685 gives the movement word (record +0x14) of the first record in use with the local id named, skipping a record
    # with bit 0x02000000; 0 for no one.
    her = nds.u32(HER_RECORD + 0x08)
    hide = lambda d: d.w32(HER_RECORD, d.u32(HER_RECORD) | 0x02000000)  # noqa: E731
    through = lambda d: d.w16(variable(0x4095), her)  # noqa: E731
    got = [movement(nds, her), movement(nds, her, 7), movement(nds, 0x4095, before=through),
           movement(nds, her, before=hide), movement(nds, 77), movement(nds, 255)]
    check("685 gives the movement word of the person with that id", her == 0
          and got == [[51], [7], [51], [0], [0], [1]], [her, got])
    # 233 gives 1 when the trainer the event's number names (as 228 counts it) has a non-zero word at +0x10 of its
    # record, else 0: two trainers of each kind, by the 3000 base and by the 5000 base.
    kinds = trainer_kinds(sys.argv[1])
    some = [i for i, k in enumerate(kinds) if k][:2] + [i for i, k in enumerate(kinds) if not k and i][:2]
    numbers = [2999 + i for i in some] + [4999 + some[0], 4999 + some[2]]
    want = [[int(kinds[n - (2999 if n < 5000 else 4999)] != 0)] for n in numbers]
    got = [doubled(nds, n) for n in numbers]
    check("233 gives whether the trainer's record has a battle kind word", got == want and {1, 0} <= {g[0] for g in got},
          list(zip(numbers, got)))
    # 234 gives the music routine the music the table pairs with the trainer's class (trdata byte 1), 1101 when no
    # pair has the class; the operand is looked up.
    rom = Rom(Path(sys.argv[1]).read_bytes())
    trdata = Narc(rom.file({p: i for i, p in rom.names.items()}["poketool/trainer/trdata.narc"]))
    nds.load(str(HOUSE))
    table = {nds.u16(MUSIC_TABLE + 4 * i): nds.u16(MUSIC_TABLE + 4 * i + 2) for i in range(MUSIC_PAIRS)}
    trainers = [1, 5, 14, 300]
    want = [[table.get(trdata.member(t)[1], 1101)] for t in trainers] + [[1111], [1101], [table[7]]]
    got = [music(nds, words(234, t, 2)) for t in trainers] + [
        music(nds, words(234, 14, 2), before=lambda n: n.w16(music_slot(n, 7) + 2, 1111)),
        music(nds, words(234, 14, 2), before=lambda n: n.w16(music_slot(n, 7), 0x3FF)),
        music(nds, words(40, 0x8004, 14, 234, 0x8004, 2))]
    check("234 plays the music paired with the trainer's class", got == want and len({g[0] for g in got}) > 2,
          [trdata.member(14)[1], got])
    # 238 gives 1 when the party has 2 or more Pokémon able to fight, else 0.
    got = [[e[1] for e in patched(nds, words(238, 0x8004, 76, 0x8004, 0, 2), before=b) if e[0] == "cry"]
           for b in (None, fighters(0), fighters(1), fighters(2), fighters(3), fighters(6))]
    check("238 gives whether two or more of the party can fight", got == [[0], [0], [0], [1], [1], [1]], got)
    # 229 enemy 1, enemy 2 (looked up); 672 partner, enemy 1, enemy 2; 239 trainer 1. The type word: 1 one enemy, 3 the
    # same twice, 0x13 two, 0x4B with a partner. The script waits: the cry after 229 is not heard in 400 frames.
    got = [battle(nds, words(229, 5, 0, 2)), battle(nds, words(229, 5, 5, 2)), battle(nds, words(229, 5, 14, 2)),
           battle(nds, words(40, 0x8004, 14, 229, 0x8004, 0, 2)), battle(nds, words(672, 9, 5, 14, 2)),
           battle(nds, words(239, 2)), battle(nds, words(229, 5, 0, 76, 25, 0, 2))]
    want = [[(1, 5, 0, 0)], [(3, 5, 0, 5)], [(0x13, 5, 0, 14)], [(1, 14, 0, 0)], [(0x4B, 5, 9, 14)], [(1, 1, 0, 0)],
            [(1, 5, 0, 0)]]
    check("229, 672 and 239 set up the battle with their trainers, and wait", got == want, got)
    # 236 gives 0 when the result word is 2 or 3; 237 gives 0 when it is 1 or 4; else 1.
    got = [[outcome(nds, c, r)[0] for r in range(6)] for c in (236, 237)]
    check("236 and 237 read the last battle's result", got == [[1, 1, 0, 0, 1, 1], [1, 0, 1, 1, 0, 1]], got)
    # +0x08 is 1 while the message window is open: her 44 opens it (0 as it starts, 1 while the test-bed script waits for A
    # at 49); 51 opens it and the script goes on in the same step (the cry after it is heard); 52 after 51 closes it.
    got = [window(nds, None), window(nds, words(51, 76, 25, 0, 2)), window(nds, words(51, 52, 2))]
    check("44 and 51 open the message window (+0x08), 52 closes it", got[0][0] == [(44, 0)] and got[0][1] == 1
          and got[1] == ([(51, 0)], 1, [25]) and got[2] == ([(51, 0), (52, 1)], 0, []), got)
    # 231 and 232 give three message kinds for 230 from the event's number: single, first of a pair, second.
    single = next(i for i, k in enumerate(kinds) if not k and i)
    double = next(i for i, k in enumerate(kinds) if k)
    numbers = [2999 + single, 2999 + double, 4999 + double, 4999 + single]
    got = [[kinds_for(nds, c, n) for n in numbers] for c in (231, 232)]
    check("231 and 232 give the trainer's message kinds", got == [[[0, 2, 0], [3, 5, 6], [7, 9, 10], [0, 2, 0]],
          [[17, 0, 0], [18, 0, 6], [19, 0, 10], [17, 0, 0]]], [numbers, got])
    # 230 fills its string with the trainer's line of that kind: the entry trtblofs and trtbl give, of bank 0x269.
    bank = read_bank(Narc(rom.file({p: i for i, p in rom.names.items()}["msgdata/pl_msg.narc"])).member(TRAINER_BANK))[1]
    asked = [(1, 0), (1, 2), (14, 0), (14, 2), (300, 0)]
    lines = [trainer_line(sys.argv[1], t, k) for t, k in asked]
    got = [trainer_text(nds, words(51, 230, t, k, 2)) for t, k in asked]
    got.append(trainer_text(nds, words(40, 0x8004, 14, 40, 0x8005, 2, 51, 230, 0x8004, 0x8005, 2)))
    want = [bank[n][:len(g)] if n is not None else None for n, g in zip(lines + [lines[3]], got)]
    # 54 builds the board (+0x13 bit 7, style at +0x12) and waits while its message prints (longer for a longer one);
    # 56 posts a request in +0x13's low bits; 57 waits until they clear: open (3) and close (2) are served 6 frames
    # after they are posted, remove (4) at once (the byte goes to 0); the script goes on 4 frames after the serve, or
    # in 57's frame when nothing is pending. Served as 57 starts: no wait; kept posted: no end.
    runs = [board(nds, sign(3, 0, 3)), board(nds, sign(0, 0, 3)), board(nds, sign(11, 0, 3)), board(nds, sign(3, 2, 3)),
            board(nds, sign(3, 0, 3, 2)), board(nds, sign(3, 0, 3, 4)), board(nds, sign(3, 0, 3), served=0x80),
            board(nds, sign(3, 0, 3), posted=0x83)]
    printed = [r[0][1][1] - r[0][0][1] for r in runs[:3]]
    served = [[f for f, _, b in r[1] if b == 0x80][1:] for r in runs[:5]]
    ok = (len(set(printed)) == 3 and all(r[1][0][2] == 0 and r[1][1][2] == 0x80 for r in runs[:6]) and runs[3][1][1][1] == 2
          and all(s and s[0] == next(f for k, f in r[0] if k == 56) + 6 for s, r in zip(served, runs[:5]))
          and all(next(f for k, f in r[0] if k == "cry") == s[-1] + 4 for s, r in zip(served, runs[:5]))
          and runs[5][1][-1][2] == 0 and runs[5][0][-1][1] == runs[5][0][-2][1]
          and runs[6][0][-1] == ("cry", runs[6][0][-2][1]) and not any(k == "cry" for k, _ in runs[7][0]))
    check("54 builds a signboard, 56 posts a request, 57 waits until it is served", ok, [printed, served, runs[5][0],
          runs[6][0], runs[7][0]])
    check("230 shows the trainer's line of that kind", all(g and g == w and len(g) + 1 >= len(bank[n])
          for g, w, n in zip(got, want, lines + [lines[3]])) and len(set(lines)) == 5, lines)
    # 523 gives the person talked to the movement code 14 + their facing (and +0x30 the facing), and goes on; with no
    # one talked to it changes nothing.
    got = [settled(nds, facing=f) for f in range(4)] + [settled(nds, talked=0), settled(nds, command=0)]
    check("523 gives the person talked to the movement code for their facing",
          got[:4] == [(14 + f, f, [25]) for f in range(4)] and got[4] == got[5], got)
    # 59 waits until the player leaves the sign: A or B gives 0, a direction turns the player that way and gives 0, X
    # gives 1; nothing pressed, it keeps waiting, and the board is left as it was.
    wait = words(59, LEFT_SIGN)
    pads = ["a", "b", "up", "down", "left", "right", "down+left", "x", None]
    got = [left_sign(nds, wait, k) for k in pads]
    want = [(2, 0, f, True) for f in (0, 0, 0, 1, 2, 3, 1)] + [(2, 1, 0, True), (None, 0xFFFF, 0, True)]
    check("59 waits for the player to leave the sign", got == want, list(zip(pads, got)))
    # 58 prints a page on the board and waits the same way, A aside; the page printed to its end gives 2. Message 3
    # waits for a press of its own, message 11 is out at once.
    page = lambda n: words(58) + bytes([n]) + words(LEFT_SIGN)  # noqa: E731
    got = [left_sign(nds, page(3), k, at=2) for k in ["left", "x", None]] + [left_sign(nds, page(11), None)]
    check("58 shows a page on the board and waits for it or for the player to leave", got[:3] == [(2, 0, 2, True),
          (2, 1, 0, True), (None, 0xFFFF, 0, True)] and got[3][1] == 2, got)
    # 62 shows the YES/NO menu and waits for the answer: A gives the entry under the cursor (0 YES, 1 NO), B 1; down
    # and up move the cursor, which stops at the ends; left, right and X do nothing. The script goes on 3 frames
    # after the key goes down.
    asked = [["a"], ["b"], ["down", "a"], ["down", "down", "a"], ["down", "up", "a"], ["up", "a"], ["right", "a"],
             ["x"], ["down"], []]
    got = [answered(nds, p) for p in asked]
    check("62 asks YES or NO", got == [(3, 0), (3, 1), (3, 1), (3, 1), (3, 0), (3, 0), (3, 0)] + [(None, 0xFFFF)] * 3,
          list(zip(asked, got)))
    # 105 writes the player's tile x and z, from their record's +0x64 and +0x6C (here the same as +0x58 and +0x60).
    got = [player_tile(nds), player_tile(nds, (7, 9)), player_tile(nds, (300, 2))]
    here = got[0][0]
    check("105 gives the player's tile", here[:2] == here[2:] and got[0][1:] == tuple(here[2:]) and got[1][1:] == (7, 9)
          and got[2][1:] == (300, 2), got)
    # 53 closes the window (+0x08 to 0) and goes on, leaving the box's tiles on the screen; 52 clears them.
    got = [closed(nds, 53), closed(nds, 52)]
    drop, close = got
    check("53 closes the window and leaves its picture", drop[1] == 0 and close[1] == 0 and drop[0][1][1] == 1
          and drop[0][1][2] > 0 and drop[0][2][2] == drop[0][1][2] and drop[2] == drop[0][1][2] and close[0][2][2] == 0
          and close[2] == 0 and drop[3] == close[3] == [25], got)
    # 188 (steps, step frames, kind, colour) fades both screens and goes on; the busy word stays set 2 x steps x step
    # frames frames; 189 lets the script go on 3 frames after that, or 3 frames after 189 when no fade runs. Kind 0 ends at full
    # black (master brightness 0x8010) or white (0x4010 for 0x7FFF), kind 1 at the picture (0); 0xFFFF keeps the
    # colour, here black, and 0x001F is black.
    cases = [(1, 1, 0, 0), (2, 1, 0, 0), (1, 2, 0, 0), (4, 1, 0, 0), (6, 1, 0, 0), (1, 4, 0, 0), (1, 1, 1, 0),
             (1, 1, 0, 0x7FFF), (1, 1, 0, 0xFFFF), (1, 1, 0, 0x001F)]
    got = [fade(nds, words(188, *c, 189, 76, 25, 0, 2)) for c in cases]
    want = [({188: 0, 189: 0, "cry": 2 * a * b + 3}, 2 * a * b, 0 if k else 0x4010 if d == 0x7FFF else 0x8010)
            for a, b, k, d in cases]
    alone = [fade(nds, words(188, 1, 1, 0, 0, 76, 25, 0, 2)), fade(nds, words(189, 76, 25, 0, 2))]
    check("188 fades the screens and 189 waits for the fade", got == want and alone == [({188: 0, "cry": 0}, 0, 0),
          ({189: 0, "cry": 3}, None, 0)], [list(zip(cases, got)), alone])
    # 3 sets its variable to the count and lowers it by 1 every other frame; the script goes on 2 x count + 1 frames
    # after the 3. A value written to the variable meanwhile is lowered from there.
    got = [counted(nds, n) for n in (1, 2, 10, 30)] + [counted(nds, 30, (5, 1)), counted(nds, 30, (5, 3))]
    lowered = [v for n in (1, 2, 10, 30) for v in [n] + [x for k in range(n - 1, -1, -1) for x in (k, k)]]
    check("3 counts its variable down", [g[0] for g in got] == [3, 5, 21, 61, 7, 11] and
          [v for g in got[:4] for v in g[1][:-1]] == lowered and got[4][1][5] == 0 and got[5][1][5:] == [2, 2, 1, 1, 0, 0, 0],
          got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
