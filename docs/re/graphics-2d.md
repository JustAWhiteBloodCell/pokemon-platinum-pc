# 2D graphics

ROM as in [rom.md](rom.md). The five 2D formats: tiles, palettes, screens (background tile maps), cells (sprites built
from tiles) and cell animations. Also the scrambling on battle and trainer sprites. Where they are:
[files.md](files.md). Compression (LZ10, on many of them): [archives.md](archives.md).

**Evidence.** `tools/re/check_g2d.py ROM.nds` (static, 2026-12-06) passes every claim marked `confirmed` here. It covers
every 2D file of the ROM, loose or in an archive (nested ones too), compressed or stored: 16,087 files. Each file is
read to its last byte, and every byte must belong to exactly one part named below, or to padding of the stated value.
Layouts and value ranges are `confirmed` that way. **What a field does on the console** is `likely` where our
converter's output looks right: battle sprites, a trainer sprite assembled from its cell (one-dimensional tiles and the
VRAM transfer part), and screens, drawn by `pt_g2d` and looked at in `.harness/`. It is a
`guess` where nothing shows it. The [Harness questions](#harness-questions) list what needs the running game.

| Tag | Files | Compressed | Chunks |
|---|---|---|---|
| `RGCN` tiles | 8,220 | 1,291 | `RAHC`, then `SOPC` in 854 |
| `RLCN` palettes | 4,251 | never | `TTLP`, then `PMCP` in 482 |
| `RCSN` screens | 1,001 | 466 | `NRCS` |
| `RECN` cells | 814 | 353 | `KBEC`, `LBAL`, `TXEU` |
| `RNAN` cell animations | 801 | 352 | `KNBA`, `LBAL`, `TXEU` |

## Common layout

All `confirmed`. Little-endian. The common 16-byte header of [archives.md](archives.md): tag, FF FE, version, file size,
16, chunk count. Then the chunks, each a 4-byte tag, a 4-byte size counting its own 8 bytes, and data. They fill the
file exactly. Versions: 1.0, or 1.1 for tiles (all tiles with `SOPC` are 1.1).

**One exception**: `data/dp_areawindow.NCGR` stores 00 00 for the byte order mark, and its file size and chunk size
are each 8 less than the bytes they span. Guess: an older version of the format, and the file is unused (the `pl_`
naming in [files.md](files.md)).

Offsets inside a chunk are counted from the start of the chunk's data (after its 8-byte head), unless said otherwise.

## Tiles (`RGCN`)

`RAHC` data:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Height in tiles, or 0xFFFF |
| 2 | 2 | Width in tiles, or 0xFFFF |
| 4 | 4 | Depth: 3 is 4 bits a pixel (32 bytes a tile), 4 is 8 bits (64 bytes a tile) |
| 8 | 4 | Mapping: 0 when the sizes are given; else 0x10, 0x100010 or 0x200010 |
| 12 | 4 | Layout: 0 or 1 when the sizes are given, 0 or 0x100 when not |
| 16 | 4 | Data size, whole tiles |
| 20 | 4 | 24: the data's offset |
| 24 | | Pixel data, to the chunk's end |

`confirmed`: both sizes are given or neither; when given, height × width tiles fill the data exactly.

**Meanings.** Pixels in a tile are rows of 8, top first. At 4 bits, the low nibble is the left pixel. Pixel value 0 is
transparent. Layout 1 stores the image row by row across the whole width instead of tile by tile. All `likely`: the
battle sprites come out right only with that reading. Sizes not given (0xFFFF) means the tiles are for cells, picked
by index. Mapping (guess, from the hardware's sprite modes) says the tile index step for cells. Layout 0x100 is a
`guess`.

**`SOPC`** (854 files): 8 bytes, 4 zero then a 2-byte width and height in tiles. They fill the data. When the tile
chunk gives sizes too, the two agree. `confirmed`. Guess: the size the tool saw.

## Palettes (`RLCN`)

`TTLP` data:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Depth, 3 or 4 as above |
| 2 | 2 | 0, or 10 (2,148 battle sprite palettes) |
| 4 | 4 | 0, or 1 (64 files, all of depth 4: extended palettes, guess) |
| 8 | 4 | A size; **not** the size of the colours: in 382 files it differs |
| 12 | 4 | 16: the colours' offset |
| 16 | | Colours, 2 bytes each, to the chunk's end, whole rows of 16 |

`confirmed`. A colour is 5 bits each of red (low), green and blue (`likely`: sprites look right). Bit 15 is set in
some colours; guess: ignored. Colour count without `PMCP`: 16, 256 or 4,096 (16 × 256).

**`PMCP`** (482 files): a 2-byte count *n*, 0xBEEF, the number 8, then *n* 2-byte slot numbers, ascending, below 16.
The colours hold exactly *n* palettes, 16 colours each at depth 3, 256 at depth 4. Guess: palette *k* of the file goes
to slot *k* of the hardware's 16, and the rest are left alone.

## Screens (`RCSN`)

`NRCS` data: width and height in pixels (2 bytes each, multiples of 8), a 4-byte kind, the entries' size, then one
entry per tile, row by row, padded with zeros to 4 bytes. `confirmed`.

| Kind | Files | Entry |
|---|---|---|
| 0, 1, 2 | 927 | 2 bytes: tile index (10 bits), flip x, flip y, palette (4 bits) |
| 0x20002 | 57 | 2 bytes, as above (guess: 256-colour, rotating background) |
| 0x10001 | 17 | 1 byte: tile index |

Entry fields are `likely`: screens drawn with them in `pt_g2d` look right. **Order beyond 256 pixels wide**: for kinds
0-2, the hardware's 32 × 32-tile blocks one after another (`likely`: of the 54 wide screens where a test of edge
continuity decides, 43 prefer it). For kind 0x20002, plain rows (`likely`, same test). What kinds 0, 1 and 2 change is a
`guess`: 1 could be 256 colours.

## Cells (`RECN`)

`KBEC` data, `confirmed`:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Cell count *n* |
| 2 | 2 | 0: 8-byte cell records; 1: 16-byte records with bounds |
| 4 | 4 | 24: the records' offset |
| 8 | 4 | Mapping, 0-2 (guess: the tile index step, ×1, ×2, ×4 of 32 bytes) |
| 12 | 4 | Offset of the VRAM transfer part, or 0 |
| 16 | 4 | 0 |
| 20 | 4 | Offset of the cells' `TACU`, or 0 |

A record: a 2-byte OAM count, a 2-byte attribute word (guess: flags for bounds and rotation), and a 4-byte offset into
the OAM area, which follows the records. The OAM entries of the cells follow one another in order, 6 bytes each. Then 0
or 2 zero bytes. 16-byte records add bounds: 2-byte signed x max, y max, x min, y min; min ≤ max for every cell with
OAM.

**OAM entries** are the console's three sprite attribute words (`likely`): y (8 bits), rotation, shape (never 3, which
the hardware does not allow: `confirmed`) in the first; x (9 bits, signed), flips, size in the second; tile index (10
bits), priority, palette in the third. 13,664 in all.

**VRAM transfer** (145 files): the largest size, 8, then per cell a 4-byte offset and size. Each cell's range follows
the one before. `confirmed`. Guess: the tiles each cell needs, copied in when the cell is shown.

**`TACU`** (116 files): tag, size, *n*, 1, 8, then one offset per cell to a 4-byte value. All the values are zero.
`confirmed`.

## Cell animations (`RNAN`)

`KNBA` data, `confirmed`:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Sequence count *n* |
| 2 | 2 | Frame count, all sequences together |
| 4 | 4 | 24: the sequences' offset |
| 8 | 4 | Frames' offset: after 16 bytes a sequence |
| 12 | 4 | Elements' offset: after 8 bytes a frame |
| 16 | 4 | 0 |
| 20 | 4 | Offset of the `TAAU`, or 0 |

**Sequence**, 16 bytes: frame count, loop frame (below the count), element kind (0-2), 1, play mode (1 or 2), and the
byte offset of its first frame. The sequences' frames lie one after another, in order.

**Frame**, 8 bytes: an element's offset, a 2-byte duration, 0xBEEF.

**Elements** are of the sequence's kind, and frames may share one:

| Kind | Bytes | Layout (`confirmed` where marked) and guess |
|---|---|---|
| 0 | 2 | cell index |
| 1 | 16 | cell index; then guess: 2-byte rotation, 4-byte scale x and y (0x2000 the most common), 2-byte x and y |
| 2 | 8 | cell index, 0xBEEF (`confirmed`), then guess: 2-byte x and y |

Between elements, and after the last, padding is 0xCC (or 0, two bytes at the very end). `confirmed`. Duration is a
`guess` in frames of the display (60 a second). Play mode 1 or 2: guess, once and loop.

**`TAAU`** (116 files): tag, size, *n*, 1, 8; then per sequence 12 bytes: its frame count, 0xBEEF, an offset to a value
(always zero) and an offset to a list of one offset per frame, each to a 4-byte value. Ten files have non-zero frame
values. `confirmed`. Meaning unknown.

## Labels and `TXEU`

Cells and animations end in `LBAL`: *k* 4-byte offsets, then *k* zero-ended names one after another, then zero
padding under 4 bytes; *k* need not be the cell count. Then `TXEU`: 4 zero bytes. `confirmed`. The names are the
makers' and are never printed or stored by our tools.

## Scrambled sprites

The battle sprites and trainer sprites store their pixels scrambled. `confirmed` by the checker on all 4,026 such
files: after unscrambling, at least a quarter of the 2-byte words are zero (blank pixels). Under a wrong key, about
one word in 65,536 would be.

- **Which**: tiles with layout 1 in `pl_pokegra`, `pl_otherpoke`, `trfgra` and `trbgra`, and in the leftovers
  `pokegra` and `otherpoke`. The 116 other tiles of the trainer archives (layout 0x100) are plain. Nothing in a file
  says it is scrambled; the reader is told by the archive.
- **How**: the pixel data as 2-byte words. The key starts as the first word, and each word is XORed with the key, then
  the key becomes key × 0x4E6D + 0x6073, kept to 16 bits. The first word therefore always reads 0. In `pokegra` and
  `otherpoke` the key starts at the last word and runs backward.
- **Exception**: the first four members of `pl_pokegra` and of `pokegra` (an unused first creature, guess) are blank
  under another constant, 0xEDF9 in place of 0x6073, and read as noise under the rule (`confirmed`). Guess: never
  shown.

Where the code does this was not looked for. The constants come from the data: blank sprite words are the key
itself.

`pl_pokegra` has six members per creature (guess, from what they show): back, back, front, front (one of each pair
empty for single-form creatures), normal palette, alternate palette.

## In the engine

- `src/formats/g2d.*` reads all five formats, refusing what the checker refuses as layout, and unscrambles sprites.
- `src/convert/g2d.*` turns tiles with a palette into an RGBA image: plain tiles, screens, and cells (one cell, or an
  animation frame). Through the cache (`g2d-rgba`).
- `tests/g2d_test.cpp` builds files in the test, truncates and corrupts them. With `PT_ROM` set, it reads every 2D file
  of the ROM.
- `pt_g2d` shows any 2D file by archive and index: palette selectable, screens and cells assembled, animations played.
  The `likely` claims above were looked at with it. When not told, it draws a file with the nearest tiles, palette or
  cells in the same archive: a guess, since the game picks them from tables not yet found.

## Harness questions

1. Cells: confirm the tile index step per mapping (0-2) by watching the sprite VRAM when a menu shows a cell.
2. Wide screens: confirm the 32 × 32 block order by reading BG VRAM while a battle background shows.
3. Palettes: what `PMCP` slots do, and whether bit 15 of a colour matters.
4. Animations: the duration unit, the play modes, and what the element's rotation and scale words mean.
5. Scrambled sprites: confirm the unscrambled pixels against VRAM in battle, and whether the four blank members are
   ever shown.
6. Tiles: what layout 0x100 changes, and screen kinds 0-2.
