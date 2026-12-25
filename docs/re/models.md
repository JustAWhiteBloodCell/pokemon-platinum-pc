# 3D models (BMD0)

The model files of the ROM: the container they share with texture sets and animations, the MDL0 block, and the
geometry it draws. ROM `CPUE` rev 0. Evidence is static, checked 2026-12-06, except where a row names a harness run
or the game's pictures.

`tools/re/check_models.py ROM.nds`:

| Fact | Value |
|---|---|
| Models read | 1,698 |
| `BMD0` files | 1,032 |
| Models embedded in the map blocks of `fielddata/land_data/land_data.narc` | 666, found by their tag; the map block's own layout is B6's |
| Claims marked `confirmed` here | the tool passes every one |
| Decoding | every model decodes completely: nodes, render commands, materials, and every display list to its last word |

What the render commands and the geometry commands do when drawn is the DS's 3D engine. Where this file says so, it
is `likely` from public hardware documentation, or a `guess` from public knowledge of the format, until a drawn frame
is compared with the harness.

- Textures: [textures.md](textures.md). Joint animation: [animations-3d.md](animations-3d.md).
- Fixed point: numbers in the DS's fixed point have 12 fraction bits.

    4096 = 1.0

## The container

Models, texture sets and animations share one container. `confirmed` for every line of this section, on all 1,881
such files.

### Header

16 bytes, then one offset a block. In order:

| Field | Value |
|---|---|
| Tag | four bytes: `BMD0`, `BTX0`, `BCA0` |
| Bytes | FF FE |
| Version | 2 for models, 1 for the others |
| File size | the file's size |
| Header size | 16 |
| Block count | the number of blocks |
| Block offsets | each block's offset |

- The first block follows the offsets.
- Each block begins with its tag and its size, and reaches exactly the next block or the end of the file.
- A model embedded in a map block is followed by the map block's other data. There the size is the model's and not
  what follows it.

### Name dictionary

A list of named entries, found throughout:

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | Zero |
| 1 | 1 | Entry count |
| 2 | 2 | The dictionary's size in bytes |
| 4 | 2 | 8 |
| 6 | 2 | Offset of the entry part: 12 + 4 x count |
| 8 | 4 | 0x17F, or 0x7F when the dictionary is empty |
| 12 | 4 x count | A lookup structure for finding names faster. Not needed: names are compared directly |
| then | 2 | Entry size |
| | 2 | Entry part size: 4 + entry size x count |
| | entry size x count | The entries |
| then | 16 x count | Names, 1-16 bytes, padded with zero bytes |

    dictionary size = lookup + entries + names   (exactly)

Every file of these three kinds holds one item: one model, one animation; texture sets hold many textures.

## The model block (MDL0)

`MDL0`, its size, then a dictionary of models with 4-byte entries: the model's offset from the start of the block.
Always one model. `confirmed`.

### Model header

Offsets from the start of the model. `confirmed` unless said otherwise.

| Offset | Size | Field |
|---|---|---|
| 0x00 | 4 | The model's size |
| 0x04 | 4 | Offset of the render commands |
| 0x08 | 4 | Offset of the materials |
| 0x0C | 4 | Offset of the shapes |
| 0x10 | 4 | Offset of the skinning matrices; equal to the size when the model is not skinned |
| 0x14 | 3 | Zero, but byte 0x15 is 1 in 6 models. Not known |
| 0x17 | 1 | Node count |
| 0x18 | 1 | Material count |
| 0x19 | 1 | Shape count |
| 0x1A | 2 | Not known; not needed |
| 0x1C | 4 | Position scale: a power of 2. Vertex positions are multiplied by it |
| 0x20 | 4 | Its inverse |
| 0x24 | 2 | Vertex count |
| 0x26 | 2 | Polygon count: triangles plus quads |
| 0x28 | 2 | Triangle count |
| 0x2A | 2 | Quad count |
| 0x2C | 12 | A box: x, y, z of one corner and its width, height and depth, 16-bit signed |
| 0x38 | 4 | The box's scale |
| 0x3C | 4 | Its inverse |
| 0x40 | | The node dictionary, then the nodes' data |

- The four counts are exactly those of the display lists (below), in every model.
- Sections follow each other in the order of the offsets: nodes, render commands, materials, shapes, skinning
  matrices.

The box: `likely` that it bounds the model at rest. Evidence: the box times its scale holds the vertex positions times
the position scale (within 2 raw units) in these models:

| Models | Box holds them |
|---|---|
| All | 1,332 of 1,698 |
| Those whose nodes all leave positions where they are | 1,274 of 1,302 |

### Nodes

The node dictionary's entries are 4 bytes: the node's offset from the start of the dictionary. A node is a transform:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Flags (below) |
| 2 | 2 | Without rotation: 1.0. With a full rotation: its first element |
| then | 12 | Translation, x, y and z, 32-bit, if bit 0 is clear |
| then | 4 or 16 | Rotation, if bit 1 is clear: a pivot (A and B, 16-bit) if bit 3 is set, else the other 8 elements of a 3x3 matrix, 16-bit, row by row |
| then | 24 | Scale, if bit 2 is clear: x, y and z, then their inverses (0 for a scale of 0) |

| Flag bits | Meaning |
|---|---|
| 0 | No translation |
| 1 | No rotation |
| 2 | No scale |
| 3 | Rotation is a pivot |
| 4-7 | The pivot's index |
| 8 | The pivot is -1 |
| 9-10 | Flip the signs of C (bit 9) and D (bit 10), as `pivotRotation`'s call in src/formats/model.cpp reads them |
| 11-15 | Always set |

`confirmed`:
- The parts present add up so that the last node ends where the render commands begin, in every model.
- Full rotations are orthonormal.
- Scales are followed by their inverses.

#### Rotation

**Pivot rotations.** A rotation with one element ±1 and the rest of its row and column zero is stored as that
element's position (0-8, row by row) and two numbers A and B. The four elements left, in reading order, are:

| Element | Value |
|---|---|
| 1st | A |
| 2nd | B |
| 3rd | C: B, with its sign flipped by its bit |
| 4th | D: A, with its sign flipped by its bit |

| Claim | Confidence | Evidence |
|---|---|---|
| A and B are a unit pair | `confirmed` | |
| Built this way, every pivot rotation in the ROM has determinant 1, as a rotation must | `confirmed` | 273 in models, 24,538 in animations |
| Which of a matrix's rows and columns are which, that is whether it is applied as written or transposed | `likely` | until a drawn frame settles it |

### Render commands

A byte list that says how to draw the model: which node's matrix to use, which material, which shape. Every list ends
with command 0x01, padded with zero bytes to a multiple of 4. Commands, with their parameter bytes:

| Command | Bytes | Meaning (`guess` unless said) |
|---|---|---|
| 0x00 | 0 | Nothing |
| 0x01 | 0 | End. `confirmed` that every list ends with it |
| 0x02 | 2 | Node visibility: node, then 0 or 1. `confirmed` that both are in range |
| 0x03 | 1 | Take a matrix from the matrix stack |
| 0x04, 0x24, 0x44 | 1 | Use a material. `confirmed` that it exists |
| 0x05 | 1 | Draw a shape. `confirmed` that it exists |
| 0x06, 0x26, 0x46, 0x66 | 3, 4, 4, 5 | A node: node, parent, flags; 0x26 also stores the result in a stack slot, 0x46 first loads one, 0x66 both. `confirmed` that node and parent exist |
| 0x07, 0x27, 0x47, 0x67 | 1, 2, 2, 3 | A node that always faces the camera, with the same variants |
| 0x08, 0x28, 0x48, 0x68 | 1, 2, 2, 3 | The same, turning about its vertical axis only |
| 0x09 | 3 + 3 x n | Skinning: a stack slot, then n, then n triples of node, stack slot and weight |
| 0x0B, 0x2B | 0 | Scale positions up by the model's position scale, and back down |
| 0x0C, 0x0D | 2 | Texture matrix for environment mapping; 2 of each in the ROM |

`confirmed`: every command in every model is one of these, with these lengths.

Counts in the ROM:

| Command | Count |
|---|---|
| 0x05 | 10,970 |
| 0x04 | 9,747 |
| 0x02 | 2,724 |
| 0x0B | 2,695 |
| 0x2B | 2,676 |
| 0x26 | 1,374 |
| 0x24 | 863 |
| 0x46 | 702 |
| 0x06 | 629 |
| 0x44 | 360 |
| 0x66 | 269 |
| 0x07 | 102 |
| 0x09 | 25 (one model) |
| 0x03 | 9 |
| 0x0C, 0x0D, 0x47 | two each |

**Skinning.** One model in the ROM is skinned.

| Claim | Confidence |
|---|---|
| Its matrices section is 84 bytes a node | `confirmed` |
| What they are: a 4x3 and a 3x3 matrix | `guess` |

The engine refuses skinned models with an error that names this until it needs one.

### Materials

At the materials offset, in order. `confirmed`.

1. The offset of the texture pairing and of the palette pairing, 2 bytes each, from the start of the section.
2. The material dictionary: 4-byte entries, the material's offset from the start of the section.
3. The texture pairing dictionary.
4. The palette pairing dictionary.
5. The lists of material ids they point to.
6. The materials.

A pairing entry is 4 bytes: the offset of a list of material ids, the list's length, and a zero byte. Its name is a
texture's (or a palette's) name. So a material learns its texture's and palette's names from the pairing that lists
it. `confirmed`:
- Lists name existing materials.
- A material is in one texture and one palette pairing at most.
- The names are those of the model's own texture set when it has one.

A material:

| Offset | Size | Field | Confidence |
|---|---|---|---|
| 0 | 2 | Zero | `confirmed` |
| 2 | 2 | Its size | `confirmed`: reaches the next material, the last one the shapes |
| 4 | 4 | Diffuse and ambient colors, as the hardware's register ([Lighting](#lighting)) | `guess` |
| 8 | 4 | Specular and emission colors | `guess` |
| 12 | 4 | Polygon attributes, as the hardware's register (below) | `guess`, except where below says |
| 16 | 4 | A mask of the above | `guess` |
| 20 | 4 | Texture parameters without an address: repeat and mirror in bits 16-19, as the hardware's register | `confirmed` that the address bits are zero; the rest `guess` |
| 24 | 6 | Not known | |
| 30 | 2 | Flags (below) | `confirmed` as the size below |
| 32 | 4 | Width and height of the texture, 16-bit each | `guess`; 0 or not a power of 2 in 316 materials |
| 36 | 8 | Two numbers, 1.0 in most | `guess`: texture size multipliers |
| 44 | | Texture matrix parts named by the flags: scale (8 bytes), rotation (4), translation (8), then the 4x4 matrix (64) | |

`confirmed`: every material is 44 bytes plus exactly the parts its flags name.

Polygon attributes, the word at 12:

| Bits | Meaning | Confidence | Evidence |
|---|---|---|---|
| | Which lights | `guess` | |
| | Which faces are drawn | `guess` | |
| 15 | Whether fog covers it | `confirmed` | `tools/harness/map_block_gloom.py` (`bit`): set or cleared in all 172 materials in memory, fog covers all or nothing |
| 16-20 | Alpha | `guess` | |
| 24-29 | The polygon ID that edge marking compares | `likely` | overworld-view.md, Edge marking |

Flags, the halfword at 30:

| Bits | Meaning |
|---|---|
| 0 | The material has a texture matrix |
| 1-3 | It has no scale, rotation or translation of it |
| 13 | A full 4x4 texture matrix |

Texture matrix parts:

| Part | Bytes | Numbers |
|---|---|---|
| Scale | 8 | two 20.12 numbers |
| Rotation | 4 | a sine and a cosine of 4.12 |
| Translation | 8 | two 20.12 numbers |
| 4x4 matrix | 64 | |

The scale, the rotation and the translation move the texture as a frame of a texture SRT animation does
([animations-3d.md](animations-3d.md)); an animation that names the material is in their place. 60 materials of the
ROM have such a matrix.

`confirmed` for the scale and the quarter turn beside the game's pictures at seven places, 2026-12-25:

| Place | Matrix | Result |
|---|---|---|
| The floors of zones 133 and 562 | scale 11.5 | look as the game's with it; more pixels differ without |
| The mud of the Great Marsh, zones 504 and 506 | turned | look as the game's with it; more pixels differ without |

Not compared: those of `ship_demo`, `demo_tengan_gra`, `demo_climax`, `wifi_lobby`, `bucket`, `hiden_effect` and
`fldeff` member 156.

### Shapes

A dictionary (4-byte entries: the shape's offset from the start of the section), then the shapes. A shape is 16
bytes, in order: two zero bytes, the size 16, flags, the offset of its display list (from the shape's start) and the
list's size. The last display list ends the section.

Flags: each `confirmed` against what the list holds, in every shape.

| Bit | The list |
|---|---|
| 0 | sets normals |
| 1 | sets colors |
| 2 | sets texture coordinates |
| 3 | restores matrices |

### Display lists

The DS's geometry commands, packed: a word of four command bytes (the first in the lowest byte), then the parameter
words of those commands in order, 32 bits each. The command set, with parameter words, is the hardware's (`likely`
for the meanings below). `confirmed`: every list in the ROM is made of these commands and ends exactly after the
parameters of its last packed word.

Used in the ROM:

| Command | Parameter words | Meaning |
|---|---|---|
| 0x00 | | Nothing (padding) |
| 0x14 | 1 | Restore a matrix |
| 0x1B | 3 | Scale |
| 0x20 | 1 | Color |
| 0x21 | 1 | Normal |
| 0x22 | 1 | Texture coordinate |
| 0x23 to 0x28 | below | Vertex |
| 0x40 | 1 | Begin primitives |
| 0x41 | 0 | End |

Vertex positions, in the model's raw units (times the position scale; 4096 is 1.0):

| Command | Words | Vertex position |
|---|---|---|
| 0x23 | 2 | x and y in the first word's halves, z in the second's low half, 16-bit signed |
| 0x24 | 1 | x, y, z in bits 0-9, 10-19, 20-29, 10-bit signed, times 64 |
| 0x25 | 1 | x and y, 16-bit signed; z as the vertex before |
| 0x26 | 1 | x and z; y as before |
| 0x27 | 1 | y and z; x as before |
| 0x28 | 1 | The vertex before plus x, y, z differences in bits 0-9, 10-19, 20-29, 10-bit signed, in raw units |

0x40's parameter, bits 0-1: separate triangles, separate quads, a triangle strip, a quad strip.

| Claim | Confidence | Evidence |
|---|---|---|
| Counting the vertices between 0x40 and 0x41 this way gives exactly each model's vertex, triangle and quad counts | `confirmed` | all 1,698 |
| The difference unit of 0x28 is raw units | `likely` | of the 128 models with nodes that move nothing and that use it, all keep their vertices in the box when the differences are raw units, and 76 do not when they are eighths of them |

Other parameters, `likely` (hardware):

| Command | Parameter |
|---|---|
| 0x22 texture coordinates | s in the low half, t in the high half, 16-bit signed, in texels with 4 fraction bits |
| 0x21 normals | x, y, z, 10-bit signed with 9 fraction bits |
| 0x20 colors | 15-bit, 5 bits each from red up |

### Lighting

`likely` (hardware) for the table, the formula and the cap at 31 below:

| Fact | Rule |
|---|---|
| When a shape is lit | its material turns lights on (polygon attribute bits 0-3, one per light) and its list sets normals (shape flag bit 0) |
| A lit vertex's color | comes from the lights, not from 0x20 or the material's diffuse color |
| The material word at 4 | diffuse in bits 0-14, ambient in bits 16-30, 5 bits each from red up |
| The field | adds specular and emission colors, and its own colors stand for the material's ([field-light.md](field-light.md)) |

For each light on, each of red, green and blue adds:

    diffuse × light's color, in 32nds with the fraction dropped, × max(0, −light · normal)
    + ambient × light's color, in 32nds

The sum stops at 31.

Evidence for the 32nds: in the trade demo's ball (trade.md, The demo, Light), its ambient (25, 25, 25) shows as 24 of
31 in the game's pictures, where 25 × 31 / 31 would be 25.

The normal is turned by the node's matrix; in the trade demo the light is not turned by the camera (trade.md).
