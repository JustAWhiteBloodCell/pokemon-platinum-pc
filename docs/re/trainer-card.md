# The trainer card

What the game builds when the field menu's player entry opens the trainer card, where it reads it from in the save,
and what the card's upper screen shows. Engine: `src/sim/card.*` builds the record, `src/apps/card_screen.*` draws it
([design](../design/trainer-card.md)). Addresses are Platinum US rev 0.

Where to look came from the explainer session (`~/pt-explainer/out/trainer-card.txt`, `records-cipher.txt`,
`card-stars.txt`). The claims below rest on harness runs.

**Runs.** `tools/harness/card_picture.py` opens the card from `grass-jit.dst` (X, Down, Down, A; one more Down once the
Pokédex is given). It breaks at 0x02071EDE, where r5 holds the record, and dumps the record. It also dumps block 0
(RAM 0x0227E1B0) as the card read it, and the upper screen. `card_screen_view --block --record` builds our record from
that block 0 and compares it field by field with the game's.
- c0: the state as it is. All fields equal.
- c1: block 0 changed before the card opens:
  - ID 12345, money 999,999, gender 1, badges 0x5A, play time 123:45;
  - Pokédex given, species 1-128 seen;
  - start time 2009-03-14 08:00, Hall of Fame time 2031-11-07 21:05:33;
  - flags 0x964 and 0x96B, section 23 + 8 = 100, block 0 + 0x3CE8 = 50;
  - polish words 0, 100, 150, 190, 199, a signature pattern;
  - records 1 = 123,456,789, ten link records 1-10.

  All fields equal, stars 4.

## The record

The card is a 0x66C-byte record that the game fills from the save each time the card opens (0x02071D40). `confirmed`
by c0 and c1, field by field; the last column says where each value comes from in block 0.

| Offset | Size | Field | From |
|---|---|---|---|
| 0x00 | 1 | 12 | constant |
| 0x01 | 1 | region | 0x81 (2 here) |
| 0x03 | 1 | stars, 0-5 | [Stars](#stars) |
| 0x04 | 1 | bit 0 own card (1), bit 1 live clock (1), bit 2 the girl, bit 3 Pokédex given | gender 0x80; given 0x1642 |
| 0x05 | 1 | 0xFF | constant |
| 0x08 | 16 | name | 0x68 |
| 0x18 | 4 | a pointer to the play time | (memory only) |
| 0x1C | 4 | money | 0x7C |
| 0x20 | 4 | Pokédex count: seen species; with the national byte (0x1643) all of 1-493, else only those with a regional number | 0x136C |
| 0x24 | 4 | score: record 1 | [Records](#records) |
| 0x28 | 2 | ID: the low half of the trainer id | 0x78 |
| 0x2A | 2 | hours | 0x8A |
| 0x2C | 2 | Hall of Fame hour | 0x3C |
| 0x2E | 1 | minutes | 0x8C |
| 0x2F | 3 | the adventure's start: year from 2000, month, day | 0x34 |
| 0x32 | 3 | Hall of Fame date | 0x3C |
| 0x35 | 1 | Hall of Fame minute | 0x3C |
| 0x38 | 4 | times linked: records 0x20 + 0x19 + 0x14 + 0x18 + 0x5B + 0x13, at most 999,999 | records |
| 0x3C | 4 | link battle wins: records 0x15 + 0x1A, at most 9,999 | records |
| 0x40 | 4 | link battle losses: records 0x16 + 0x1B, at most 9,999 | records |
| 0x44 | 4 | link trades: records 0x13 + 0x18, at most 99,999 | records |
| 0x48 | 8 × 4 | badge i: bit 0 owned (0x82 bit i), polish × 2 above it | polish 0x5B88 + 4i |
| 0x68 | 0x600 | signature | 0x5BA8 |
| 0x668 | 2 | XOR check of the record | not read |

Notes on the fields:
- **Dates.** Block 0 + 0x34 and + 0x3C are 8-byte counts of seconds from 2000-01-01; the high word was 0 in every run.
  In c0, 820,584,273 is 2026-01-01 12:04, and the card holds 26/1/1. In c1 the written times came back as the dates
  and the hour and minute. `confirmed`.
- **The Hall of Fame fields** are 0 unless flag 0x964 is set. `confirmed`: they were 0 in c0 and filled in c1.
- **The caps** on the link sums are `likely`. The explainer read them; no run reached them. Each record also has a
  cap of its own (999,999,999 or 999,999 by a table at 0x02100984); the engine does not apply it, which is not checked.

## Records

Section 20 is 0x1BC bytes at block 0 + 0x61B0.
- **Layout.** +0 is record 0 (u32, not encrypted). +4 .. +0x1B7 are encrypted:
  - records 1-0x46 are u32 at 4 × id;
  - records 0x47-0x93 are u16 at 0x11C + 2 × (id − 0x47).
- **Seed.** +0x1B8 is a u16 checksum, the 16-bit sum of the plain bytes +4 .. +0x1B7; +0x1BA is a u16 key. The seed is
  the u32 at +0x1B8 (checksum low, key high).
- **Cipher.** Each u16 in order is XORed with the high half of the next state of the game's LCG (×0x41C64E6D +
  0x6073), starting from the seed.

`confirmed`:
- in c0 the decrypted bytes sum to the stored checksum (25), and record 1 is 23, the card's score;
- in c1 records set by decrypting, changing, summing and encrypting again were read by the game: the card's score and
  link counts were the predicted sums.

## Stars

One star for each test that passes, so 0-5. The order is the game's (0x02071F28):
1. Flag 0x964 is set.
2. Every species 1-493 is caught (caught and seen bits) except 151, 249, 250, 251, 385, 386 and 489-493: 482 of them.
3. Any of the u16 at section 23 + 0, + 4, + 8, + 0xC or + 0x10 (block 0 + 0x68E0) is 100 or more.
4. Any of flags 0x968-0x96C is set.
5. The low 20 bits of block 0 + 0x3CE8 are 50 or more.

`confirmed` together for tests 1, 3, 4 and 5: c1 sets one value for each and the record holds 4. Each test alone,
test 2, the other indexes and flags, and the thresholds are `likely` (the explainer's reading; not run one by one).

## The upper screen

The card screen draws only the upper screen with keys; the lower screen (the badge case, its lid and rubbing) is
touch only and is not described here. All art is in `graphic/trainer_case.narc`. Words are bank 616, months bank 414
(message m − 1 for month m).

**Layers.** Three layers are drawn, from the back:
- the backdrop: 16-colour tiles 28 with screen 37;
- the card's face: 256-colour tiles 27 with screen 35 for the front, 36 for the back;
- the top layer: the figure (tiles 31, screen 40 for the boy, 41 for the girl) on the front, and the words.

**Colours.** The 256 colours of member 0, then three overwrites:
- the card's colour member (the star count, or 6 without the Pokédex) replaces colours 16-63 and 240-255;
- member 10's first 16 colours replace colours 0-15.

The words use colour 0xF1 with shadow 0xF2 in `pl_font.narc` member 0.

**Words.** Each window starts at a tile and shows bank 616 message n (n = the window) at its left edge. Values end at
x 136 (narrow windows) or 224 (wide ones) from the window's left edge. Numbers are digits 0x121-0x12A.

| Window | Tile | Value |
|---|---|---|
| 0 | (2, 4) | ID, 5 digits with zeros |
| 1 | (2, 6) | name |
| 2 | (2, 9) | money: message 14 with the number unpadded |
| 3 | (2, 12) | Pokédex count: message 21; label and value only with bit 3 |
| 4 | (2, 15) | score |
| 5 | (2, 18) | time: message 16 (hours, minutes as 2 digits with a zero); the colon is message 11 at x 205 |
| 6 | (2, 20) | start date: message 17 (month name, day as 2 digits with a zero, year as 2 digits with a zero) |
| 7 | (2, 2) | back: Hall of Fame date (message 17) on line 0 and time (message 15) on line 1; without a date, message 20, and message 15 with message 12 in both places |
| 8 | (2, 7) | back: times linked, message 22 |
| 9 | (2, 9) | back: message 18 at x 112, wins ending at 160, message 19 at x 176, losses ending at 224 |
| 10 | (2, 11) | back: link trades, message 22 |

**Signature.** On the back, the 0x600 bytes are 192 tiles of 1 bit a pixel, 8 bytes a tile, bit 0 leftmost. Each set
bit is colour 1, laid in order over tiles x 4-27, y 14-21.

`confirmed`: the engine's pictures match the game's in every pixel at 5 bits a colour:
- c0's front and back;
- c1's front (gold card with four stars, the girl, the Pokédex row), with and without the colon;
- c1's back (Hall of Fame date and time, link counts, signature).

That the month is message m − 1 of bank 414 is confirmed by months 1 and 3, the day's zero by days 1 and 7. The
other card colours (stars 0 and 4 and member 6 were drawn), other versions' figures (version bytes 10 and 11) and
Union Room figures are `likely` or not read.

## Timing, keys and sounds

**Timing.** The card draws every second frame: in a per-frame run (`.harness/scratch/card/timing.py`) every picture
lasts two frames. The upper screen fades in from black over about 10 frames once the field has faded out. `confirmed`
by that run; the fade's own curve is not described.

**The colon** is drawn as the card opens. It goes 22 frames after the fade ends, then stays off 30 frames and on 30
frames in turn. `confirmed` by the per-frame run (pixel (222, 150) over 200 frames, two saves).

**Turning (A).** A turns the card. The face (backdrop excluded) is scaled across about x 128, in 2-frame steps:
- 8 steps shrinking;
- 7 steps as a thin line, during which the side changes;
- 7 steps growing.

`confirmed` by a picture every 2 frames (`.harness/scratch/card/flip.py`). The scale values are `likely`:
- shrinking: 0x1080 less 32, 64, … a step (from the explainer);
- the line: 0x24;
- growing: 0x24 plus 2048, 1024, … 32, ending at 0x1000.

Taller by 0x1080 while turning is also `likely`. The engine's picture of a turning card is close but not equal: 4,717
pixels differ at the seventh step, from how the hardware scales.

**Closing (B)** fades out and goes back to the field menu.

**Sounds.** `confirmed` by logging the sound routine (0x02005748, r0):
- 0x5DC as the menu choice, then 0x695 as the card opens;
- 0x696 as it turns;
- 0x5DC as B closes it.

Only A and B do anything on the upper screen.
