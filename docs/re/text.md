# Text

How the game stores its messages: the banks, their obfuscation, the character codes and the control codes inside
messages. ROM as in [rom.md](rom.md). Every claim is static (read from the ROM files) unless its row names a harness
run.

No text and no character table are in the repository. `tools/re/dump_text.py` writes decoded messages to
`.harness/text/` ([Characters](#characters)).

## Evidence

| Claims | Confidence | Evidence |
|---|---|---|
| the bank, message, packing, command-parameter and font-layout claims marked `confirmed` | `confirmed` | `tools/re/check_text.py ROM.nds` (static, 2026-12-06) passes. It decodes all 76,264 messages of the 1,348 banks into codes, with every byte of every bank accounted for, and finds no code outside the font. |
| what a control code *does* on screen | `guess` | where the codes stand in the decoded text; not observed in a running game. A guess until a harness run shows it. |

Every other `confirmed` row names its own run or test, or says no checker tests it.

## Where

| File (FAT id) | What |
|---|---|
| `msgdata/pl_msg.narc` (404) | 724 banks: the game's messages, one bank a member (`likely`: the zone table names banks in it, [encounter-tables.md](encounter-tables.md)) |
| `msgdata/msg.narc` (403) | 624 banks of the same layout, with an older command convention ([Commands](#commands)); whether the game reads them is unknown |
| `msgdata/scenario/scr_msg.narc` (405) | 16 files of another, plain layout ([The plain archive](#the-plain-archive)) |
| `graphic/pl_font.narc` (371) member 0 | the font that draws the codes ([Font](#font)) |
| `data/UTF16.dat` (300) | the ROM's own table of Unicode values for codes 1-244 ([Characters](#characters)) |

## Bank

Little-endian. `confirmed` for every line.

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Message count *n* |
| 2 | 2 | Seed *s* |
| 4 | 8 × *n* | Table: per message, offset in bytes and length in 2-byte words, both obfuscated |
| 4 + 8*n* | | Messages, obfuscated, one after another in table order, with no gaps; the last ends at the bank's end |

**Table obfuscation.** For message *i* (from 0):

*k* = (*s* × 0x2FD × (*i* + 1)) mod 0x10000

stored offset = true offset XOR (*k* × 0x10001); stored length = true length XOR (*k* × 0x10001)

So the same 16 bits cover both halves of each word.

**Message obfuscation.** Message *i* is a run of 2-byte words. The seed does not enter it.

key of the first word = (0x91BD3 × (*i* + 1)) mod 0x10000

key of each next word = (key of the previous word + 0x493D) mod 0x10000

Each word is XORed with its key.

## Messages

After de-obfuscation, a message is a run of 2-byte codes ending with **0xFFFF**, which appears nowhere else in it
(`confirmed`).

| Code | Meaning | Confidence |
|---|---|---|
| 1 to 509 | A character: code *c* draws glyph *c* − 1 of the font | `confirmed` as a range; the offset by one: [Font](#font) |
| 0xE000 | Line break | `guess` |
| 0x25BC | Wait for the player, then start a new box of text | `guess` |
| 0x25BD | Wait for the player, then scroll up one line | `guess` |
| 0xFFFE | A command: the next code is its id, the one after the number of parameters, then the parameters | `confirmed` as layout; meanings: [Commands](#commands) |
| 0xF100 | The rest of the message is packed ([Packed messages](#packed-messages)); only ever as the first code | `confirmed` |
| 0xFFFF | End | `confirmed` |

### Commands

Ids fall in four groups by their high byte.

**In `pl_msg`** (`confirmed`; `check_text.py` tests the counts of uses): groups 0x01 and 0x06 always take two
parameters, the second zero; groups 0x02 and 0xFF always take one. 8,377 + 131 + 191 + 4,083 uses.

The Guess column is a `guess` ([Evidence](#evidence)) except where its row says `confirmed`.

| Group | Parameters | Guess |
|---|---|---|
| 0x01xx | buffer number (0-18), 0 | Insert a value the game put in a numbered buffer. The low byte says what kind of value (a name, a number, an item and so on); 60-odd kinds are in use |
| 0x06xx | buffer number, 0 | The same for another family of values |
| 0x02xx | one number | Layout: 0x0203's parameter (7-140) looks like a horizontal position in pixels; 0x0200-0x0202 are rare |
| 0xFF00 | one number (small values, and 255) | Text colour; 255 likely goes back to the default |
| 0xFF01 | 200 (of 100 or 200) | The letters' size from there: each pixel row of a letter but its first two is drawn twice, into the line below, its width the same (`confirmed`, `tools/harness/message_tall.py`) |
| 0xFF01 | 100 (of 100 or 200) | The size is likely back to normal |

**In `msg`** (`confirmed`; `check_text.py` tests the count of uses and the split into four and two): the
commands of group 0x01 take one parameter (6,257 uses), except four that take none and two that take two;
there is no group 0x06. This is how the two sets differ most.

### Packed messages

1,735 messages. `confirmed` for every step:

1. 0xF100 is the first code; the words after it carry 15 bits each, low bits first.
2. The codes are read from that bit stream 9 bits at a time.
3. Code 0x1FF ends the run early, and then the bits left are all ones.
4. Otherwise the run goes on to the 0xFFFF, and the leftover bits (fewer than 9) are all zero or all ones.

Every packed code is a character, 1-509 (`confirmed`). Packing seems to be used for short names.

## Font

`graphic/pl_font.narc` member 0. The archive has 8 members; members 1, 2 and 3 are also 33,101 bytes and have the
same layout, except that member 3's cell width (byte 12) is 12, not 16. Members 4-7 are other files. `confirmed` as
layout; `check_text.py` tests all four fonts.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | 16: header size |
| 4 | 4 | Offset of the widths |
| 8 | 4 | Glyph count: 509 |
| 12 | 4 | Bytes 16, 16, 2, 2: a 16 × 16 cell made of 2 × 2 tiles of 8 × 8 |
| 16 | 64 × 509 | Glyphs: four tiles, left to right then top to bottom |
| widths | 509 | One byte a glyph: its advance in pixels |

| Glyph tile | Layout |
|---|---|
| Row | one little-endian word, its first (leftmost) pixel in the top two bits |
| Values 1 and 2 | ink: the letter and its shadow |
| Values 0 and 3 | background |

**Code *c* draws glyph *c* − 1** (`confirmed`, static, two ways):

| Way | What it showed |
|---|---|
| 1 | The most common code in the banks draws a blank glyph, as a space should. |
| 2 | Every code in use draws ink, except six blank glyphs, and those six all have different widths: they are spaces of different sizes, not missing glyphs. |

The banner check ([Characters](#characters)) confirms it again for letters.

The engine does not need Unicode to show text: it draws glyph *c* − 1 for code *c* and advances by its width.

## Characters

A table from codes to Unicode is needed only for tools, and for the PC where text meets the keyboard. It is built
from observation, kept out of the repository, and checked against the ROM.

| Codes | Source | Confidence | Evidence |
|---|---|---|---|
| 1-244 | `data/UTF16.dat` in the ROM: a byte order mark, then one UTF-16 value per code, 1-244, in code order | `likely` | |
| 1-244 | Its values are the Japanese syllabaries and full-width forms, which match the glyphs drawn for those codes | | looked at, not a checker |
| 245-509 | Read off the glyph sheet that `dump_text.py --font` draws to `.harness/text/font.png`, written by a person into `.harness/text/glyphs.txt` (code, tab, text) | | |

From the sheet alone:

| Codes | What |
|---|---|
| 0x121-0x12A | digits |
| 0x12B onwards | capitals, then small letters, in alphabet order |
| after those | accented letters, punctuation and symbols |

**Check.** `dump_text.py` decodes the banks with the table, and writes nothing unless the English title words in the
ROM's banner (UTF-16, plain) are found in the decoded messages. With the labels the check passes. Without them it
fails. `confirmed` for the letters those words contain; the rest of the labels are as good as the reading of the
sheet.

**Output.** `dump_text.py ROM.nds` writes `.harness/text/pl_msg/NNNN.txt` and `msg/NNNN.txt`, one line per message.
It refuses an output folder inside the repository other than `.harness/`.

| In the message | Written as |
|---|---|
| line break | `\n` |
| waits | `{page}` and `{scroll}` |
| command | `{ID:params}` |
| code without a label | `{CODE}` |

## The plain archive

`msgdata/scenario/scr_msg.narc`: 16 files. **This archive is not decoded**, and the checker claims only its
container. That the game reads it is unknown.

| Part | Layout | Confidence |
|---|---|---|
| Count | 2 bytes: *n* | `confirmed` |
| Bytes 2-3 | two zero bytes | `confirmed` |
| Offsets | *n* × 4 bytes, counted from byte 4 | `confirmed` |
| Entry *k* | from its offset to the next one (the last to the end of the file); the first starts right after the offsets | `confirmed` |
| Obfuscation and 0xFFFF ends | none | |
| Contents | Some entries read as plain codes for the Japanese syllabaries with 0xE000 and 0x25BC, but others hold zero words and codes past the font at regular places | |
| Contents | Those places move by two words per entry, so the entries likely carry something besides text | `guess` |

## In the engine

`src/formats/text.*` reads a bank into messages of character codes, layout codes and commands (no Unicode),
unpacking packed messages, and reads the font into glyph pixels and widths. `tests/text_test.cpp` builds banks and a
font in the test; with `PT_ROM` set it also reads every bank of the ROM.

It refuses everything the checker refuses:

- a table entry not where the last message ended
- a message past the bank, or bytes after the last
- a missing or early 0xFFFF
- a command past its message
- 0xF100 not first
- packed fill bits that are wrong
- codes outside the font
