# 3D models (BMD0)

ROM `CPUE` rev 0. Evidence, static, checked 2026-12-06:

- `tools/re/check_models.py ROM.nds` reads 1,698 models: 1,032 `BMD0` files and 666 embedded in the map blocks of
  `fielddata/land_data/land_data.narc` (found by their tag; the map block's own layout is B6's). It passes every claim
  marked `confirmed` here. Every model decodes completely: nodes, render commands, materials, and every display list
  to its last word.

What the render commands and the geometry commands do when drawn is the DS's 3D engine. Where this file says so, it
is `likely` from public hardware documentation, or a `guess` from public knowledge of the format, until a drawn frame
is compared with the harness. Textures are in [textures.md](textures.md); joint animation in
[animations-3d.md](animations-3d.md). Numbers in the DS's fixed point have 12 fraction bits: 4096 is 1.0.

## The container

Models, texture sets and animations share one container. `confirmed` for every line, on all 1,881 such files.

**Header**, 16 bytes and then one offset a block: the four-byte tag (`BMD0`, `BTX0`, `BCA0`); the bytes FF FE; a
version (2 for models, 1 for the others); the file's size; the header's size, 16; the number of blocks; then each
block's offset. The first block follows the offsets. Each block begins with its tag and its size, and reaches exactly
the next block or the end of the file. A model embedded in a map block is followed by the map block's other data, so
there the size is the model's and not what follows it.

**Name dictionary.** A list of named entries, found throughout:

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

The dictionary's size is exactly lookup, entries and names. Every file of these three kinds holds one item: one
model, one animation; texture sets hold many textures.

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

The four counts are exactly those of the display lists (below), in every model. The box times its scale holds the
vertex positions times the position scale (within 2 raw units) in 1,332 of 1,698 models, and in 1,274 of the 1,302
whose nodes all leave positions where they are: `likely` that it bounds the model at rest.

Sections follow each other in the order of the offsets: nodes, render commands, materials, shapes, skinning matrices.

### Nodes

The node dictionary's entries are 4 bytes: the node's offset from the start of the dictionary. A node is a transform:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Flags: bit 0 no translation, bit 1 no rotation, bit 2 no scale, bit 3 rotation is a pivot; bits 4-7 the pivot's index; bit 8 the pivot is -1; bits 9-10 flip the signs of C and D; bits 11-15 always set |
| 2 | 2 | Without rotation: 1.0. With a full rotation: its first element |
| then | 12 | Translation, x, y and z, 32-bit, if bit 0 is clear |
| then | 4 or 16 | Rotation, if bit 1 is clear: a pivot (A and B, 16-bit) if bit 3 is set, else the other 8 elements of a 3x3 matrix, 16-bit, row by row |
| then | 24 | Scale, if bit 2 is clear: x, y and z, then their inverses (0 for a scale of 0) |

`confirmed`: the parts present add up so that the last node ends where the render commands begin, in every model;
full rotations are orthonormal; scales are followed by their inverses.

**Pivot rotations.** A rotation with one element ±1 and the rest of its row and column zero is stored as that
element's position (0-8, row by row) and two numbers A and B. The four elements left, in reading order, are A, B, C,
D, where C is B and D is A, each with its sign flipped by its bit. `confirmed` that A and B are a unit pair and that,
built this way, every pivot rotation in the ROM (273 in models, 24,538 in animations) has determinant 1, as a
rotation must. Which of a matrix's rows and columns are which, that is whether it is applied as written or transposed,
is `likely` until a drawn frame settles it.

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

`confirmed`: every command in every model is one of these, with these lengths. Counts in the ROM: 0x05 10,970,
0x04 9,747, 0x02 2,724, 0x0B 2,695, 0x2B 2,676, 0x26 1,374, 0x24 863, 0x46 702, 0x06 629, 0x44 360, 0x66 269,
0x07 102, 0x09 25 (one model), 0x03 9, and two each of 0x0C, 0x0D and 0x47.

**Skinning.** One model in the ROM is skinned. Its matrices section is 84 bytes a node (`confirmed`); what they are is
a `guess` (a 4x3 and a 3x3 matrix). The engine refuses skinned models with an error that names this until it needs one.

### Materials

At the materials offset: the offset of the texture pairing and of the palette pairing (2 bytes each, from the start
of the section), then the material dictionary (4-byte entries: the material's offset from the start of the section),
the texture pairing dictionary, the palette pairing dictionary, the lists of material ids they point to, and the
materials. `confirmed`.

A pairing entry is 4 bytes: the offset of a list of material ids, the list's length, and a zero byte. Its name is a
texture's (or a palette's) name. So a material learns its texture's and palette's names from the pairing that lists
it. `confirmed`: lists name existing materials, a material is in one texture and one palette pairing at most, and the
names are those of the model's own texture set when it has one.

A material:

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | Zero. `confirmed` |
| 2 | 2 | Its size. `confirmed`: reaches the next material, the last one the shapes |
| 4 | 4 | Diffuse and ambient colors, as the hardware's register. `guess` |
| 8 | 4 | Specular and emission colors. `guess` |
| 12 | 4 | Polygon attributes, as the hardware's register: which lights, which faces are drawn, whether fog covers it in bit 15, alpha in bits 16-20, the polygon ID that edge marking compares in bits 24-29. `guess`; the ID `likely` (overworld-view.md, Edge marking); bit 15 `confirmed` by `tools/harness/map_block_gloom.py` (`bit`): set or cleared in all 172 materials in memory, fog covers all or nothing |
| 16 | 4 | A mask of the above. `guess` |
| 20 | 4 | Texture parameters without an address: repeat and mirror in bits 16-19, as the hardware's register. `confirmed` that the address bits are zero; the rest `guess` |
| 24 | 6 | Not known |
| 30 | 2 | Flags: bit 0 the material has a texture matrix, bits 1-3 that it has no scale, rotation or translation of it, bit 13 a full 4x4 texture matrix. `confirmed` as the size below |
| 32 | 4 | Width and height of the texture, 16-bit each. `guess`; 0 or not a power of 2 in 316 materials |
| 36 | 8 | Two numbers, 1.0 in most. `guess`: texture size multipliers |
| 44 | | Texture matrix parts named by the flags: scale (8 bytes), rotation (4), translation (8), then the 4x4 matrix (64) |

`confirmed`: every material is 44 bytes plus exactly the parts its flags name.

The scale and the translation are two 20.12 numbers each, the rotation a sine and a cosine of 4.12, and they move the
texture as a frame of a texture SRT animation does ([animations-3d.md](animations-3d.md)); an animation that names the
material is in their place. `confirmed` for the scale and the quarter turn beside the game's pictures at seven places,
2026-12-25: the floors of zones 133 and 562 (scale 11.5) and the mud of the Great Marsh (zones 504 and 506, turned)
look as the game's with them, and at each place more pixels differ without. 60 materials of the ROM have such a matrix.
Those of `ship_demo`, `demo_tengan_gra`, `demo_climax`, `wifi_lobby`, `bucket`, `hiden_effect` and `fldeff` member 156 were not compared.

### Shapes

A dictionary (4-byte entries: the shape's offset from the start of the section), then the shapes. A shape is 16
bytes: two zero bytes, the size 16, flags, the offset of its display list (from the shape's start) and the list's
size. Flags: bit 0 the list sets normals, bit 1 colors, bit 2 texture coordinates, bit 3 it restores matrices; each
`confirmed` against what the list holds, in every shape. The last display list ends the section.

### Display lists

The DS's geometry commands, packed: a word of four command bytes (the first in the lowest byte), then the parameter
words of those commands in order, 32 bits each. The command set, with parameter words, is the hardware's
(`likely` for the meanings below). `confirmed`: every list in the ROM is made of these commands and ends exactly
after the parameters of its last packed word.

Used in the ROM: 0x00 nothing (padding), 0x14 restore a matrix (1), 0x1B scale (3), 0x20 color (1), 0x21 normal (1),
0x22 texture coordinate (1), 0x23 to 0x28 vertex (below), 0x40 begin primitives (1), 0x41 end (0).

| Command | Words | Vertex position, in the model's raw units (times the position scale; 4096 is 1.0) |
|---|---|---|
| 0x23 | 2 | x and y in the first word's halves, z in the second's low half, 16-bit signed |
| 0x24 | 1 | x, y, z in bits 0-9, 10-19, 20-29, 10-bit signed, times 64 |
| 0x25 | 1 | x and y, 16-bit signed; z as the vertex before |
| 0x26 | 1 | x and z; y as before |
| 0x27 | 1 | y and z; x as before |
| 0x28 | 1 | The vertex before plus x, y, z differences in bits 0-9, 10-19, 20-29, 10-bit signed, in raw units |

0x40's parameter, bits 0-1: separate triangles, separate quads, a triangle strip, a quad strip. Counting the vertices
between 0x40 and 0x41 this way gives exactly each model's vertex, triangle and quad counts (`confirmed`, all 1,698).
The difference unit of 0x28 is `likely`: of the 128 models with nodes that move nothing and that use it, all keep
their vertices in the box when the differences are raw units, and 76 do not when they are eighths of them.

Texture coordinates (0x22): s in the low half, t in the high half, 16-bit signed, in texels with 4 fraction bits.
Normals (0x21): x, y, z, 10-bit signed with 9 fraction bits. Colors (0x20): 15-bit, 5 bits each from red up.
`likely` (hardware).

### Lighting

A shape is lit when its material turns lights on (polygon attribute bits 0-3, one per light) and its list sets normals
(shape flag bit 0); then the vertex's color comes from the lights, not from 0x20 or the material's diffuse color. For
each light on, each of red, green and blue adds the material's diffuse color times the light's, in 32nds with the
fraction dropped, times how far the light faces the normal (−light · normal, at least 0), and the ambient color times
the light's, in 32nds; the sum stops at 31. The field adds specular and emission colors, and its own colors stand for
the material's ([field-light.md](field-light.md)). The material word at 4 holds diffuse in bits 0-14 and ambient in
bits 16-30, 5 bits each from red up. `likely` (hardware), and in the trade demo's ball (trade.md, The demo, Light) the
32nds are seen: its ambient (25, 25, 25) shows as 24 of 31 in the game's pictures, where 25 × 31 / 31 would be 25. The
normal is turned by the node's matrix; in the trade demo the light is not turned by the camera (trade.md).
