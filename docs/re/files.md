# Map of the file system

What each area of the ROM's file system holds, as far as structure tells: counts, containers and the tags members
carry. For picking RE targets. ROM and containers as in [rom.md](rom.md) and [archives.md](archives.md). Nothing here
was observed in a running game.

**Evidence.**

| Claim | Source | Confidence |
|---|---|---|
| Counts, sizes and tags | `tools/re/survey_files.py ROM.nds [prefix]` (static, 2026-12-06), one line a file | none: facts about the bytes that repeat exactly. No checker asserts them, so they are not `confirmed` in the sense of [README.md](README.md), but they are not in doubt |
| What the data means | the directory and file names (written by the game's makers and left in the ROM), and the tags' public meanings | `guess` everywhere on this page unless said otherwise |

Run `survey_files.py` for anything not listed here. A worker who takes an area confirms its meaning with a checker
or the harness.

Paths are as the ROM names them, so they can be found; ids are FAT ids. Names like `pl_x` beside `x` are common
(see Pairs below).

## Tags

Tagged members carry a common 16-byte header ([archives.md](archives.md)). Tags as stored, with their public meaning
(`guess`):

| Tag | Usual name | Meaning |
|---|---|---|
| `RGCN` | NCGR | 2D tiles (character graphics) |
| `RLCN` | NCLR | 2D palettes |
| `RCSN` | NSCR | 2D screens: tile maps for backgrounds |
| `RECN` | NCER | 2D cells: sprites built from tiles |
| `RNAN` | NANR | 2D cell animations |
| `BMD0` | NSBMD | 3D models (may embed textures) |
| `BTX0` | NSBTX | 3D texture sets |
| `BCA0` | NSBCA | 3D skeletal animations |
| `BTA0` | NSBTA | 3D texture coordinate animations |
| `BTP0` | NSBTP | 3D texture pattern (flipbook) animations |
| `BMA0` | NSBMA | 3D material colour animations |
| `BVA0` | NSBVA | 3D visibility animations |
| `SDAT` | | sound archive: sequences, banks, wave archives, streams |
| ` APS` | SPA | particle effects (this tag has no common header; it starts the data) |

"Untagged" below means members with no tag: game tables, scripts, text and the like, whose formats are the game's own.
Fixed-size untagged members (every member the same size) are almost always one record each: a table indexed by
member number.

## Overview

| Count | What |
|---|---|
| 462 | files in all |
| 122 | overlays: code, ids 0-121 ([rom.md](rom.md)) |
| 340 | named files, in 89 directories |
| 215 | named files that are archives, holding 53,586 members |
| the rest | loose files, almost all under `data/` |

| Area | Holds (guess unless said) | Targets |
|---|---|---|
| `fielddata/` | the overworld: map blocks, the world grid, events, scripts, encounters, building models | B6, B7, B8, B5 |
| `data/mmodel/` | overworld character models and field effects | B5 |
| `poketool/` | creature data: base stats, evolution, learnsets, battle sprites, icons, trainers | B7, B4 |
| `msgdata/` | text | B3 |
| `data/sound/` | sound | B9 |
| `battle/` | battle backgrounds, sprites, move scripts, trainer AI, the battle facilities' data | B4 and later |
| `wazaeffect/`, `particledata/` | move animations: scripts, sprites, particles | later |
| `graphic/`, `arc/`, `application/`, `resource/eng/`, `demo/`, `contest/` | menus, screens and minigames: mostly 2D, some 3D | B4 |
| `itemtool/` | item table and icons | later |
| `data/` (loose) | small 2D and 3D files, resource lists, tables | various |
| `dwc/`, `data/utility.bin` | network library data (two identical 930 KB files) | none |

## Overworld: `fielddata/`

| File (id) | Structure | Meaning (`guess` unless said) |
|---|---|---|
| `land_data/land_data.narc` (332) | 666 untagged, 2,972-64,212 bytes; 16 MB, the largest archive. Every member has a `BMD0` model inside it (all 666, not at offset 0) | map blocks: terrain, collision, heights, placed buildings and the block's model (B6). The prime target for maps |
| `mapmatrix/map_matrix.narc` (333) | 289 untagged, 13-4,508 bytes | grids of map blocks: which block sits where in each world or interior (B6) |
| `maptable/mapname.bin` (334) | loose, 9,488 bytes, starts with letters | a table of map or zone names or codes |
| `areadata/area_data.narc` (321) | 75 × 8 bytes | per-area settings: which texture and building sets a map uses |
| `areadata/area_map_tex/map_tex_set.narc` (324) | 74 × `BTX0` | map texture sets, one per area |
| `areadata/area_build_model/areabm_texset.narc` (323) | 71 × `BTX0` | building textures per area |
| `areadata/area_build_model/area_build.narc` (322) | 71 untagged, 4-278 bytes | lists of building models per area |
| `areadata/area_move_model/move_model_list.narc` (325) | 75 untagged, mostly 4 bytes | character models per area |
| `build_model/build_model.narc` (326) | 590 × `BMD0` | buildings and props placed on maps (B5) |
| `build_model/build_model_matshp.dat` (327) | loose, 6,400 bytes | per-building material or shape data |
| `eventdata/zone_event.narc` (331) | 534 untagged, 16-1,660 bytes | per-zone events: people, signs, warps, triggers (B8) |
| `script/scr_seq.narc` (337) | 1,124 untagged, 4-9,132 bytes | event scripts (B8) |
| `encountdata/pl_enc_data.narc` (330) | 183 × 424 bytes | wild encounter tables, one per zone: `confirmed` layout in [encounter-tables.md](encounter-tables.md). `d_` and `p_` beside it are the same size and layout: other games' tables |
| `mm_list/move_model_list.narc` (335) | 16 untagged | character model lists |
| `pokemon_trade/fld_trade.narc` (336) | 4 × 80 bytes | in-game trades |
| `tornworld/` (338, 339) | 11 untagged; 12 × 2,048 bytes | one special area's layout and attributes |

Loose files in `data/` that belong here too:

| File | Structure and meaning |
|---|---|
| `fld_anime*.bin` | 11 × 72 bytes, each starting with a path |
| `fldtanime.narc` | 52 `BTX0`: animated map textures |
| `arealight.narc` | 4 untagged: [lighting](field-light.md) |
| `weather_sys.narc` | weather sprites |
| `field_cutin.narc` | |
| `ug_*`, `underg_radar`, `ugroundeffect*`, `tmap_*` | the underground's files |

`frontier/script/fr_script.narc` (340): 11 untagged, 252-13,492 bytes: scripts for the battle facilities.

## Models: `data/mmodel/`

| File (id) | Structure | Meaning (`guess`) |
|---|---|---|
| `mmodel.narc` (308) | 470: 421 `BTX0`, 24 `BMD0`, 25 untagged | overworld characters: each a texture set of animation frames, drawn on a few shared models (B5) |
| `fldeff.narc` (307) | 201: 145 `BMD0`, 15 `BTX0`, 13 `BCA0`, 10 `BTP0`, 5 `BTA0`, 12 untagged | field effects: grass, water, shadows, footprints |

Other 3D:

| File (id) | Holds |
|---|---|
| `data/demo_climax.narc` (179) | models and four kinds of animation |
| `data/guru2.narc` (209) | |
| `graphic/wifi_lobby.narc` (393) | |
| `arc/demo_tengan_gra.narc` (139) | |
| `arc/ship_demo*.narc` (145, 146) | |

## Creatures and trainers: `poketool/`

| File (id) | Structure | Meaning (`guess` unless said) |
|---|---|---|
| `personal/pl_personal.narc` (421) | 508 × 44 bytes | base stats and attributes: `confirmed` layout in [species.md](species.md), with `evo`, `wotbl` and `pl_growtbl` |
| `personal/evo.narc` (417) | 508 × 44 bytes | evolution |
| `personal/wotbl.narc` (423) | 508 untagged, 4-44 bytes | level-up learnsets |
| `personal/pl_growtbl.narc` (420) | 8 × 404 bytes, identical to `growtbl` | experience curves |
| `pokegra/pl_pokegra.narc` (434) | 2,964: 1,812 `RGCN`, 988 `RLCN`, 164 empty | battle sprites: tiles and palettes per creature (B4) |
| `pokegra/pl_otherpoke.narc` (433) | 253: `RGCN` and `RLCN` | sprites of alternate forms |
| `pokegra/height.narc`, `*_o.narc` (428-431) | 1-byte members, some empty | per-sprite vertical offsets |
| `pokegra/poke_shadow*.narc`, `poke_yofs.narc` (435-437) | one member of 494 bytes each | per-creature shadow and offset tables |
| `icongra/pl_poke_icon.narc` (415) | 547: 540 `RGCN`, 1 palette, cells and animations | menu icons |
| `pokefoot/pokefoot.narc` (427) | 494 compressed `RGCN` | footprints |
| `pokeanm/pl_pokeanm.narc` (425), `pokeanime/` (410, 411) | untagged | sprite animation data |
| `trainer/trdata.narc` (439) | 928 × 20 bytes | trainers (B7, battles) |
| `trainer/trpoke.narc` (440) | 928 untagged, 8-108 bytes | trainers' teams |
| `trgra/trfgra.narc`, `trbgra.narc` (442, 441) | 2D tiles, palettes, cells, animations | trainer sprites |
| `trmsg/` (443, 444) | one member each | trainer battle lines: an index and offsets |
| `waza/pl_waza_tbl.narc` (445) | 471 × 16 bytes | moves |
| `pokezukan.narc` and kin (412-414) | one small member each | encyclopedia orderings |
| `poke_edit/pl_poke_data.narc` (424) | one member, 43,966 bytes | unknown |
| `personal/pms.narc` (422) | not an archive despite its name: 1,016 untagged bytes | |

## Text: `msgdata/`

| File (id) | Structure | Meaning (`guess`) |
|---|---|---|
| `pl_msg.narc` (404) | 724 untagged, 18-313,988 bytes; 4.4 MB | every message bank of the game, one bank a member (B3) |
| `msg.narc` (403) | 624 untagged; 2.7 MB | an older set of banks; whether the game reads it is unknown |
| `scenario/scr_msg.narc` (405) | 16 untagged | a few more banks |

The banks are untagged and not compressed, but the bytes do not read as plain text: the banks are likely encoded or
scrambled.

| File (id) | Structure | Meaning |
|---|---|---|
| `data/str2uni.bin` (254) | 4,832 bytes | likely a character table |
| `data/UTF16.dat` (300) | | likely a character table |
| `graphic/pl_font.narc` (371) | 4 untagged members of 33,101 bytes each, plus tiles and palettes | fonts |

## Sound: `data/sound/`

| File (id) | Size |
|---|---|
| `pl_sound_data.sdat` (309) | 7.9 MB |
| `sound_data.sdat` (310) | 7.5 MB |

- Both are loose `SDAT` files.
- Their common header is 0x40 bytes, not 16.
- Whether the game reads the second is unknown (B9).

## Battles: `battle/`, `wazaeffect/`, `particledata/`

| Files (ids) | Structure | Meaning (`guess`) |
|---|---|---|
| `battle/graphic/` (153-160) | the `pl_` ones (158, 159) are larger; many members compressed | backgrounds and sprites |
| `battle/skill/` (161-163) | untagged, small | move effect scripts and sequences |
| `battle/tr_ai/tr_ai_seq.narc` (164) | one member, 42 KB | trainer AI scripts |
| `battle/b_tower`, `b_pl_tower`, `b_pl_stage` (148-152) | fixed-size records (16 and up to 204 bytes) | facility teams and trainers |
| `wazaeffect/we.arc` (454) | 501 untagged (one a move) | move animation scripts |
| `wazaeffect/we_sub.narc` (455) | beside `we.arc` | |
| `wazaeffect/effectclact/` (456-459) | 37 sets of compressed 2D tiles, cells and animations, and palettes | |
| `wazaeffect/effectdata/` (460, 461), `particledata/` (406-409) | ` APS` files, 485 for moves | particle files |

## Menus, screens and minigames

Mostly 2D sets (tiles, palettes, screens, cells, animations), some with 3D:

| Area (ids) | Holds |
|---|---|
| `graphic/` (341-398) | 58 archives |
| `arc/` (134-147) | |
| `application/` (122-133) | |
| `resource/eng/` (447-453) | English-specific art |
| `demo/` (312-319) | title, intro, hatching, evolution |
| `contest/` (165-167) | |
| `itemtool/itemdata/item_icon.narc` (400) | 711 tiles and palettes |

Untagged tables among them:

| File (id) | Structure | Meaning (`guess`) |
|---|---|---|
| `itemtool/itemdata/pl_item_data.narc` (402) | 446 × 34 bytes | items |
| `nuts_data.narc` (401) | 64 × 12 bytes | |
| `contest/data` (165) | | |
| `application/zukanlist/zkn_data/` (129-133) | three archives of 4,954 small members each, one per game | encyclopedia data |

## Loose files in `data/`

139 files:

| Count | Kind |
|---|---|
| 11 | `BTX0` |
| 2 | `BMD0` |
| 2 | `BCA0` |
| about 30 | 2D files |
| 20 | small archives (above) |
| | untagged tables |

Among these:

| Files | Structure | Meaning |
|---|---|---|
| two Nitro-style files: `eoo.dat`, `plbr.dat` | start with the maker's name | likely sent to other consoles over wireless |
| 30 `.resdat` and 7 `.cldat` files | small tables | naming 2D resources for menus |
| 12 `.txt` and two `.naix` files | plain text left by the game's tools | resource lists and C headers naming archive members |

The `.naix` headers are `likely` the makers' index of member names for two archives; do not copy them.

## Pairs

Many files exist twice: a name with `pl_` and one without (and in `encountdata/`, `d_`, `p_` and `pl_`). The other
pairs differ in size.

| Byte-identical pair |
|---|
| overlays 0, 2, 3, 15, 89, 103 (all 32 bytes) |
| `battle/graphic/b_plist_gra` and `pl_b_plist_gra` |
| `data/wm.ncgr` and `pl_wm.ncgr` |
| the two `utility.bin` |
| `growtbl` and `pl_growtbl` |
| `pokeanm` and `pl_pokeanm` |

The `pl_` file is the `likely` one in use, the other a leftover of the game this one was built from. Confirm with a
watch on the file's FAT entry in the harness before relying on it.

## Compression

Only archive members are compressed, only with LZ10, and only 2D tiles, screens, cells and cell animations
([archives.md](archives.md)). A reader must try the rule on every member, not per archive. Archives with many
compressed members:

- `battle/graphic`
- `contest/graphic`
- `graphic/box`
- `graphic/poketch`
- `poketool/pokefoot`
- `resource/eng/frontier_graphic` and `zukan`
- `wazaeffect/effectclact`
- `application/custom_ball`
