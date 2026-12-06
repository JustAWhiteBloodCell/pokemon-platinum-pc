# Texture sets (BTX0, and TEX0 inside BMD0)

ROM `CPUE` rev 0. Evidence, static, checked 2026-12-06:

- `tools/re/check_textures.py ROM.nds` finds 1,681 texture sets (715 `BTX0` files, and 966 `BMD0` models that carry
  their own) with 12,917 textures, and passes every claim marked `confirmed` here.

The container (header, blocks, name dictionary) is shared with models and animations; it is described in
[models.md](models.md#the-container). All values are little-endian. Where a texture's pixels end up on screen is the
DS's texture hardware; what the hardware does with each format is `likely` (public hardware documentation) until the
harness compares a drawn frame.

## The file

A `BTX0` file has the container header with version 1 and exactly one block, `TEX0`. A model file (`BMD0`) may carry
the same `TEX0` block after its model block. `confirmed`.

## The TEX0 block

Offsets from the start of the block. Every line `confirmed` unless it says otherwise.

| Offset | Size | Field |
|---|---|---|
| 0x00 | 4 | `TEX0` |
| 0x04 | 4 | Block size |
| 0x08 | 4 | Zero |
| 0x0C | 2 | Size of the texel data, in units of 8 bytes |
| 0x0E | 2 | Offset of the texture dictionary: always 60 |
| 0x10 | 4 | Zero |
| 0x14 | 4 | Offset of the texel data |
| 0x18 | 4 | Zero |
| 0x1C | 2 | Size of the compressed (4x4) texel data, in units of 8 bytes |
| 0x1E | 2 | The texture dictionary's offset again |
| 0x20 | 4 | Zero |
| 0x24 | 4 | Offset of the compressed texel data |
| 0x28 | 4 | Offset of the compressed textures' index data, half the size of their texel data |
| 0x2C | 4 | Zero |
| 0x30 | 4 | Palette data size in units of 8 bytes, in the low 16 bits. Bit 31: set exactly when the set has a palette for four-color textures. Bits 16-30 zero |
| 0x34 | 4 | Offset of the palette dictionary, right after the texture dictionary |
| 0x38 | 4 | Offset of the palette data, which runs to the end of the block |

After the two dictionaries come, end to end: texel data, compressed texel data, compressed index data, palette data.
No texture set of this ROM uses the compressed (format 5) or direct (format 7) textures, so those sizes are 0 in
practice; the engine refuses both formats with an error that names them, until a file needs them.

### Texture entries

The texture dictionary's entries are 8 bytes. First word, like the hardware's texture parameter register:

| Bits | Field |
|---|---|
| 0-15 | Offset of the texels in the texel data (or the compressed texel data, for format 5), in units of 8 bytes. `confirmed`: every texture's texels lie inside its data |
| 16-19 | Zero. `confirmed` |
| 20-22 | Width: 8 shifted left by this. `confirmed` as above |
| 23-25 | Height, the same way. `confirmed` as above |
| 26-28 | Format, 1-7 (below). `confirmed` that it is never 0 |
| 29 | Color 0 of the palette is transparent. `likely` (hardware) |
| 30-31 | Zero. `confirmed` |

Second word: the low 11 bits are the width again (`confirmed`). Bits 11-21 hold the height in all but one entry, and
bit 31 is set in all but that same one. What they are for is not known, and nothing here reads them.

Counts of formats in this ROM: 1: 443, 2: 2,312, 3: 9,884, 4: 82, 6: 196.

### Palette entries

4 bytes: the offset of the palette in the palette data, in units of 8 bytes (`confirmed`: inside the data); then a
flag, 0 or 1, 1 for a palette made for four-color textures (`confirmed`: a set has such palettes exactly when it has
four-color textures, and every model that pairs a four-color texture pairs it with such a palette, and only then).
A palette has no length of its own: it is as long as the texture that uses it needs.

## Formats

Texels are stored row after row, the first row the top one, with no gaps. In a byte, the leftmost texel is in the
lowest bits. Colors are 15-bit, 5 bits each of red, green and blue from the lowest bits up, and an alpha of 5 bits
(0 to 31) where the format has one. `likely` for every line (hardware).

| Format | Bits | Texel |
|---|---|---|
| 1 | 8 | Bits 0-4 a palette index (32 colors), bits 5-7 alpha in eighths |
| 2 | 2 | A palette index, 4 colors |
| 3 | 4 | A palette index, 16 colors |
| 4 | 8 | A palette index, 256 colors |
| 5 | 2 | Compressed in blocks of 4x4 texels; not used in this ROM |
| 6 | 8 | Bits 0-2 a palette index (8 colors), bits 3-7 alpha |
| 7 | 16 | A color, with bit 15 for opaque; not used in this ROM |

For formats 2, 3 and 4, color 0 is transparent when bit 29 of the texture entry says so. Alpha in eighths (format 1)
becomes 0-31 as `a * 4 + a / 2`. `likely`.

## How models name them

A model names its textures and palettes by their dictionary names ([models.md](models.md#materials)). A model with
its own `TEX0` names only textures and palettes from it (`confirmed`, 4,458 pairings). Models without one, the
overworld characters of `data/mmodel/mmodel.narc` and the map blocks, take theirs from other files; which file
goes with which model is for B5's viewer to choose by hand and for later work (characters, B6) to find in the game.
