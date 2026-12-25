# 3D animations (BCA0, BMA0, BTA0, BTP0, BVA0)

ROM `CPUE` rev 0. Evidence, static, checked 2026-12-06:

- `tools/re/check_models.py ROM.nds` reads all 183 `BCA0`, 24 `BMA0`, 98 `BTA0`, 72 `BTP0` and 3 `BVA0` files of the ROM
  and passes every claim marked `confirmed` here.

What the kinds do to a model is a `guess` from their layouts and names, except where a section says a harness run
shows it ([field-moves.md](field-moves.md), Break).

# Joint animation (BCA0)

The container is the one in [models.md](models.md#the-container): a `BCA0` file has version 1 and one block, `JNT0`,
which holds a dictionary of animations (4-byte entries: the animation's offset from the block's start). Always one
animation. `confirmed`. An animation moves a model's nodes: for each node and each frame, a translation, a rotation and
a scale that replace the node's own (`confirmed`, Joints).

## Animation header

| Offset | Size | Field |
|---|---|---|
| 0x00 | 4 | `J`, 0, `A`, `C`. `confirmed` |
| 0x04 | 2 | Frame count. `confirmed` non-zero |
| 0x06 | 2 | Joint count |
| 0x08 | 4 | 0, or 1 in 11 animations. Not known; `guess`: whether it loops |
| 0x0C | 4 | Offset of the pivot table |
| 0x10 | 4 | Offset of the rotation matrix table |
| 0x14 | 2 x joints | Offset of each joint's data |

Offsets are from the start of the animation. In order, `confirmed`: header, joint data (aligned to 4), the pivot
table, the matrix table, then track data, which ends the block (or 2 bytes before it).

## Joints

A joint starts with a 32-bit tag. Its top byte is the joint's own index, so joint i moves node i of the model
(`confirmed`). Bits, `confirmed` that the parts named add
up to exactly the joint's data and that bits 2, 7, 10 and 14-23 are always zero:

| Bit | Meaning |
|---|---|
| 0 | No data: none of the three parts |
| 1 | No translation |
| 3, 4, 5 | Translation x, y, z is constant: 4 bytes, the value. Else a track: 8 bytes |
| 6 | No rotation |
| 8 | Rotation is constant: 4 bytes, a rotation index (below) and two zero bytes. Else a track: 8 bytes |
| 9 | No scale |
| 11, 12, 13 | Scale x, y, z is constant: 8 bytes, the value and its inverse. Else a track: 8 bytes |

A part that is absent is none: no translation, no rotation, scale 1. The node's own value is not taken. `confirmed`:
`tools/harness/model_joint_parts.py` takes away one part at a time, in RAM, from a joint of three buildings whose nodes
have their own (424 the translation, 540 the rotation, 213 the scale). Each picture is the one with the part constant at
none, pixel for pixel, and differs from the one with the node's own value. Bit 0 does the same for all three.

No model that play draws moves by it (a scan of the ROM on 2026-12-23, not a checker). In each of the 82 pairs of a
building and a joint animation that bm_anime_list.narc names, a part that is absent is none in the node too, and so in
the other archives whose joint animations play draws (hiden_effect, ev_pokeselect, titledemo).

## Tracks

A track is two words: information, and the offset of its values from the start of the animation. Information:
bits 0-15 the first frame, always 0; bits 16-27 the last frame, always the frame count; bit 29 values are 16-bit
instead of 32-bit; the other bits zero. Rotation tracks never set bit 29. `confirmed`. With no bit for a step, every
frame has its value: there is nothing to interpolate.

| Track | A frame's value |
|---|---|
| Translation | 32-bit fixed point, or 16-bit with bit 29 |
| Scale | the value and its inverse, 32-bit each, or 16-bit each with bit 29 |
| Rotation | a 16-bit rotation index |

`confirmed`: the values of different tracks never overlap, unless two tracks share the same values whole (261 do).

## Rotations

A rotation index with bit 15 set names an entry of the pivot table, otherwise of the matrix table; bits 0-14 are
the entry. `confirmed` that every index used is inside its table.

**Pivot table**, 6 bytes an entry: a half-word with the pivot's position in bits 0-3 (0-8), its sign in bit 4 and the
sign flips of C and D in bits 5 and 6, then A and B. The rotation is built as for a model's node
([models.md](models.md#nodes)). `confirmed`: A and B are a unit pair, the other bits are zero, and every one of the
24,538 entries used is a rotation of determinant 1.

**Matrix table**, 10 bytes an entry: five half-words. Each holds a matrix element in its top 13 bits (signed, 12
fraction bits): the first row, then the first two of the second row. The low 3 bits of the five make the second row's
last element: 13 bits, signed, 12 fraction bits. From the highest: bit 0 of the fifth half-word (the sign), then the
low 3 bits of the first, second, third and fourth. Bits 1 and 2 of the fifth are always 0. The third row is the cross
product of the first two. `confirmed`: read so, the first two rows are orthonormal within 2/4096 in every one of the
6,876 entries used.

# The other three: shared layout

Each file has version 1 and one block (`MAT0`, `SRT0` or `PAT0`), whose dictionary holds one animation (4-byte
entries: its offset from the block's start). The animation starts with a tag (`M`, 0, then `AM`, `AT` or `PT`) and a
non-zero frame count (half-word 4). `confirmed`. In `BMA0` and `BTA0` half-word 6 is 0 or 1 (`confirmed`; meaning not
known). A second dictionary, by material name, says what each material does; offsets below are from the animation's
start. Every track's frame count is the animation's, and no track's values overlap another's unless shared whole.
`confirmed`. No track has a bit for a step: every frame has its value.

## Material animation (BMA0, block MAT0)

The material dictionary is at animation + 8, 20-byte entries: five tracks of 4 bytes, in the order diffuse, ambient,
specular, emission, alpha (the order is a `guess`; alpha is last: its values are 0-31 and it is the track that changes
in 50 of 61). A track is a half-word V and a half-word of information: bits 0-12 the frame count, bit 13 V is the
value for every frame, bits 14-15 zero. Without bit 13, V is the offset of one value a frame: a byte for alpha (0-31), a
half-word for a color (BGR555, bit 15 clear). `confirmed`.

## Texture SRT animation (BTA0, block SRT0)

The material dictionary is at animation + 8, 40-byte entries: five tracks of 8 bytes, in the order scale S, scale T,
rotation, translation S, translation T (a `guess` from the values: the third is always a rotation, below). A track is
a half-word frame count, a half-word of flags, and a word W. Flags: bit 13 W is the value for every frame; bit 12, for a
track that is not constant, its values are 16-bit instead of 32-bit; no other bit. `confirmed`. Values are fixed point
with 12 fraction bits. A rotation is two signed half-words, sine then cosine, a unit pair: W itself when constant,
else one pair a frame at offset W. `confirmed`.

How it moves a coordinate, in units of the texture: S is taken from s and T added to t, then each is multiplied by its
scale, the shift with it. So where S falls the picture goes left on a texture whose s runs right, and where T falls,
down. `confirmed` beside the game's pictures, 2026-12-25:

| Model, zone | Tracks S, T over a round | In the game |
|---|---|---|
| 242, the Pastoria Gym's water (122) | 0 to -1, 0 to -1, 121 frames | 2 pixels left and 2 down in 16 frames |
| 158, lights on a console (305) | 0 to 2, none, 61 frames | right, 1 pixel in 4 frames |
| 455, a pool (373) | both 0 to -0.5, both scales 2, 450 frames | left and down, 1 pixel in 32 frames: twice the track |

That the scale is from the texture's corner, not its middle, is `likely`: the pool's picture lies so on both
axes if its round is about 55 frames in as the film begins, which is not measured. Every scale in the ROM's files is constant. That a turn is about
the middle, and comes before the shift, is a `guess`: the only turn compared, the Great Marsh's mud by its materials'
own matrix (models.md), is a quarter, and its picture is the same turned about the corner or the other way.

## Texture pattern animation (BTP0, block PAT0)

After the frame count: a byte T, a byte P, a half-word offset of T texture names and a half-word offset of P palette
names, 16 bytes each, palette names right after the texture names. The material dictionary is at animation + 12,
8-byte entries: a key count, zero, a half-word that is the key count over the frame count in 1/4096ths, and the keys'
offset. A key is 4 bytes: the frame it starts at (half-word; the first is 0, then rising, below the frame count), a
texture index below T and a palette index below P. `confirmed`. A material wears the texture and palette of the last key
at or before the frame (a `guess`).

## Node visibility animation (BVA0, block VIS0)

After the frame count: a half-word node count, a half-word size of the animation, a zero half-word, then at + 12 one bit
a node a frame, frame after frame with no padding between, to the next whole word. `confirmed` (three files). The lowest
bit of a byte comes first, and 1 draws the node (`likely`: read so, demo_tengan_gra.narc member 81 shows one more node of
its glow after another, as the scene of command 763 does). The engine drops a triangle whose first corner's node is not
drawn.
